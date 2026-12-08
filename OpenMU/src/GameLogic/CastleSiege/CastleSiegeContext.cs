// <copyright file="CastleSiegeContext.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.CastleSiege;

using System.Collections.Concurrent;
using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Views.CastleSiege;

/// <summary>
/// Holds the runtime state of Castle Siege for one game context.
/// </summary>
/// <remarks>
/// Runtime registrations and <see cref="ExecutionLock"/> are scoped to this game context. Deployments which run
/// multiple game-server processes require external coordination when registrations are changed concurrently.
/// </remarks>
public partial class CastleSiegeContext : IEventStateProvider, IDisposable
{
    private static readonly TimeSpan JoinSideEffectDuration = TimeSpan.FromDays(7);

    private readonly IGameContext _gameContext;
    private readonly object _guildRebindLock = new();
    private readonly ConcurrentDictionary<Player, CastleSiegeJoinSide> _notifiedPlayerJoinSides = new();
    private readonly ConcurrentDictionary<Player, byte> _siegeMapPlayers = new();
    private volatile bool _isInitialized;
    private int _isDisposed;

    /// <summary>
    /// Initializes a new instance of the <see cref="CastleSiegeContext"/> class.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    /// <param name="configuration">The Castle Siege configuration.</param>
    public CastleSiegeContext(IGameContext gameContext, CastleSiegeConfiguration configuration)
        : this(gameContext, configuration, TimeProvider.System)
    {
    }

    /// <summary>Creates a siege using the same clock for the schedule, map machinery and views.</summary>
    /// <param name="gameContext">The game context.</param>
    /// <param name="configuration">The Castle Siege configuration.</param>
    /// <param name="timeProvider">The clock used by the siege runtime.</param>
    public CastleSiegeContext(
        IGameContext gameContext,
        CastleSiegeConfiguration configuration,
        TimeProvider? timeProvider = null)
    {
        this.Clock = timeProvider ?? TimeProvider.System;
        this._gameContext = gameContext;
        this.Configuration = configuration;
        this.Schedule = new CastleSiegeSchedule(configuration.StateSchedule);
        this.NpcController = new CastleSiegeNpcController(this);
    }

    /// <summary>
    /// Gets the current state.
    /// </summary>
    public CastleSiegeState CurrentState { get; internal set; }

    /// <summary>
    /// Gets the UTC time at which the current state started.
    /// </summary>
    public DateTime StateStartTimeUtc { get; internal set; }

    /// <summary>
    /// Gets the UTC time at which the current state ends.
    /// </summary>
    public DateTime StateEndTimeUtc { get; internal set; }

    /// <summary>
    /// Gets the Castle Siege configuration.
    /// </summary>
    public CastleSiegeConfiguration Configuration { get; }

    /// <summary>
    /// Gets the persistent Castle Siege state.
    /// </summary>
    public CastleSiegeData SiegeData { get; private set; } = null!;

    /// <summary>
    /// Gets the guild registrations keyed by their persistent guild identifier.
    /// </summary>
    public ConcurrentDictionary<Guid, CastleSiegeGuildRegistration> RegisteredGuilds { get; } = new();

    /// <summary>
    /// Gets the selected guilds keyed by their runtime guild identifier.
    /// </summary>
    public ConcurrentDictionary<uint, CastleSiegeGuildParticipant> FinalGuildList { get; } = new();

    /// <summary>
    /// Gets the assigned join sides keyed by persistent character identifier.
    /// </summary>
    public ConcurrentDictionary<Guid, CastleSiegeJoinSide> PlayerJoinSides { get; } = new();

    /// <summary>
    /// Gets the participating characters keyed by their persistent character identifier.
    /// </summary>
    public ConcurrentDictionary<Guid, CastleSiegeParticipant> ParticipantTracking { get; } = new();

    /// <summary>
    /// Gets or sets the runtime identifier of the guild which currently owns the castle during the battle.
    /// </summary>
    public uint? MiddleOwnerGuildId { get; set; }

    /// <summary>
    /// Gets the active Castle Siege NPCs.
    /// </summary>
    public CastleSiegeNpcRoster ActiveNpcs { get; } = new();

    /// <summary>
    /// Gets the controller for Castle Siege NPC lifecycle and lookup operations.
    /// </summary>
    public CastleSiegeNpcController NpcController { get; }

    /// <summary>
    /// Gets or sets the player which currently operates the Crown.
    /// </summary>
    public Player? CrownUser { get; set; }

    /// <summary>
    /// Gets the players which currently operate the Crown switches.
    /// </summary>
    public Player?[] SwitchUsers { get; } = new Player?[2];

    /// <summary>
    /// Gets or sets the accumulated Crown operation time.
    /// </summary>
    public TimeSpan CrownAccumulatedTime { get; set; }

    /// <summary>
    /// Gets or sets a value indicating whether the Crown can currently be operated.
    /// </summary>
    public bool IsCrownAvailable { get; set; }

    /// <inheritdoc />
    public bool IsEventRunning => this.CurrentState == CastleSiegeState.Start;

    /// <summary>
    /// Gets the remaining time of the current state.
    /// </summary>
    public TimeSpan RemainingTime => this.GetRemainingTime(this.Clock.GetUtcNow().UtcDateTime);

    /// <summary>
    /// Gets the persistent character identifiers which have already received their participation reward in this cycle.
    /// </summary>
    internal ConcurrentDictionary<Guid, byte> RewardedParticipantIds { get; } = new();

    /// <summary>
    /// Gets the persistent guild identifiers which have already received their guild score award in this cycle.
    /// </summary>
    internal ConcurrentDictionary<Guid, byte> ScoredGuildIds { get; } = new();

    internal TimeProvider Clock { get; }

    internal bool IsDisposed => Volatile.Read(ref this._isDisposed) != 0;

    /// <summary>
    /// Gets or sets the player whose active Crown attempt was announced to the client.
    /// </summary>
    internal Player? PreviousCrownUser { get; set; }

    /// <summary>
    /// Gets or sets the UTC time of the previous Crown progress update.
    /// </summary>
    internal DateTime LastCrownUpdateUtc { get; set; }

    /// <summary>
    /// Gets the switch information which was last broadcast to the siege map, keyed by network object identifier.
    /// </summary>
    internal Dictionary<ushort, CastleSiegeSwitchInfo> LastBroadcastSwitchInfos { get; } = [];

    /// <summary>
    /// Gets or sets the Crown availability which was last broadcast to the siege map.
    /// </summary>
    internal bool? LastBroadcastCrownAvailability { get; set; }

    /// <summary>
    /// Gets a value indicating whether the context has been initialized.
    /// </summary>
    internal bool IsInitialized => this._isInitialized;

    /// <summary>
    /// Gets the game context.
    /// </summary>
    internal IGameContext GameContext => this._gameContext;

    /// <summary>
    /// Gets the configured weekly schedule.
    /// </summary>
    internal CastleSiegeSchedule Schedule { get; }

    /// <summary>
    /// Gets the lock which prevents overlapping timer executions for this context.
    /// </summary>
    internal SemaphoreSlim ExecutionLock { get; } = new(1, 1);

    /// <summary>
    /// Gets or sets the next regular notification time.
    /// </summary>
    internal DateTime NextNotificationUtc { get; set; } = DateTime.MaxValue;

    /// <summary>
    /// Gets or sets the next NPC persistence time.
    /// </summary>
    internal DateTime NextNpcSaveUtc { get; set; } = DateTime.MaxValue;

    /// <summary>
    /// Gets or sets the next economy persistence time.
    /// </summary>
    internal DateTime NextEconomySaveUtc { get; set; } = DateTime.MinValue;

    /// <summary>
    /// Gets or sets a value indicating whether the in-memory economy state needs to be persisted.
    /// </summary>
    internal bool IsEconomyPersistencePending { get; set; }

    /// <summary>
    /// Gets or sets the next participant tracking time.
    /// </summary>
    internal DateTime NextParticipantUpdateUtc { get; set; } = DateTime.MaxValue;

    /// <summary>
    /// Gets the Ready-state countdown values which have already been sent.
    /// </summary>
    internal HashSet<int> SentReadyCountdownMinutes { get; } = new();

    /// <summary>
    /// Gets or sets the last force-state request processed by this context.
    /// </summary>
    internal int LastForceRequestVersion { get; set; }

    /// <inheritdoc />
    public bool IsSpawnWaveActive(byte waveNumber) => false;

    /// <inheritdoc />
    public void Dispose()
    {
        if (Interlocked.Exchange(ref this._isDisposed, 1) != 0)
        {
            return;
        }

        this.RegisteredGuilds.Clear();
        this.FinalGuildList.Clear();
        this.PlayerJoinSides.Clear();
        this.ParticipantTracking.Clear();
        this.RewardedParticipantIds.Clear();
        this.ScoredGuildIds.Clear();
        this._notifiedPlayerJoinSides.Clear();
        this._siegeMapPlayers.Clear();
        this.CrownUser = null;
        this.PreviousCrownUser = null;
        Array.Clear(this.SwitchUsers);
        this.ExecutionLock.Dispose();
    }

    /// <summary>
    /// Initializes the context at the state which contains <paramref name="utcNow"/>.
    /// </summary>
    /// <param name="utcNow">The current UTC time.</param>
    /// <returns>The initialized state period.</returns>
    internal async ValueTask<CastleSiegeStatePeriod> InitializeAsync(DateTime utcNow)
    {
        this.SiegeData = await this.LoadDataAsync().ConfigureAwait(false)
            ?? await this.CreateDataAsync().ConfigureAwait(false);
        this.NpcController.InitializePersistentStructures();
        await this.LoadRegistrationsAsync().ConfigureAwait(false);
        await this.LoadFinalGuildListAsync().ConfigureAwait(false);
        var period = this.Schedule.GetCurrentEventPeriod(utcNow);
        this.SetPeriod(period);
        await this.InitializeSiegeMapPlayersAsync().ConfigureAwait(false);
        this.NextNpcSaveUtc = utcNow.AddMinutes(2);
        this._isInitialized = true;
        return period;
    }

    /// <summary>
    /// Sets the current state period.
    /// </summary>
    /// <param name="period">The state period.</param>
    internal void SetPeriod(CastleSiegeStatePeriod period)
    {
        this.CurrentState = period.State;
        this.StateStartTimeUtc = period.StartUtc;
        this.StateEndTimeUtc = period.EndUtc;
        this.NextNotificationUtc = DateTime.MaxValue;
        this.SentReadyCountdownMinutes.Clear();
    }

    /// <summary>
    /// Gets the remaining time at the specified UTC time.
    /// </summary>
    /// <param name="utcNow">The current UTC time.</param>
    /// <returns>The remaining time.</returns>
    internal TimeSpan GetRemainingTime(DateTime utcNow)
    {
        var remaining = this.StateEndTimeUtc - utcNow;
        return remaining > TimeSpan.Zero ? remaining : TimeSpan.Zero;
    }
}
