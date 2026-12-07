// <copyright file="BotFeaturePlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Bots;

using System.Collections.Concurrent;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Feature plugin that spawns and maintains server-side bots.
/// Appears in the "Feature Plugins" section of the admin panel next to the MU Helper and reset features.
/// </summary>
[PlugIn]
[Display(Name = "Bots", Description = BotFeaturePlugIn.FeatureDescription)]
[Guid("6F3A2B91-7C4E-4D88-9A1F-2E5C0B7A4D63")]
public partial class BotFeaturePlugIn : IFeaturePlugIn, IPeriodicTaskPlugIn, ISupportCustomConfiguration<BotConfiguration>,
    ISupportDefaultCustomConfiguration
{
    private const string FeatureDescription = "Spawns server-side bots which hunt monsters on the maps. " +
        "Configure the accounts to animate and enable the feature.";

    /// <summary>
    /// Delay before the first spawn attempt, giving the server time to finish starting up
    /// (maps, configuration and plugins fully initialized).
    /// </summary>
    private static readonly TimeSpan StartupDelay = TimeSpan.FromSeconds(15);

    private static readonly TimeSpan MaintenanceInterval = TimeSpan.FromSeconds(60);
    private static readonly TimeSpan PartyReformInterval = TimeSpan.FromMinutes(60);

    /// <summary>
    /// The typical activity of a player base by local hour (0..1): quietest in the early morning,
    /// busiest in the evening. Scales between <see cref="BotConfiguration.MinOnlineSharePercent"/>
    /// and 100% of the bot population.
    /// </summary>
    private static readonly double[] ActivityByHour =
    [
        0.30, 0.15, 0.05, 0.00, 0.00, 0.05, 0.10, 0.20, 0.30, 0.35, 0.40, 0.45,
        0.50, 0.50, 0.55, 0.60, 0.70, 0.80, 0.90, 1.00, 1.00, 0.95, 0.80, 0.50,
    ];

    /// <summary>
    /// The state of the feature, per game server: the plugin instance is shared by all game servers of
    /// the process, while <see cref="ExecuteTaskAsync"/> is called by each of them separately. One shared
    /// state would mean the server whose timer fires first animates the whole population (which is how
    /// the bots used to end up on a single server), and the other servers doing nothing at all.
    /// </summary>
    private readonly ConcurrentDictionary<IGameContext, ServerState> _states = new();
    private readonly TimeProvider _timeProvider;

    /// <summary>Initializes a new instance of the <see cref="BotFeaturePlugIn"/> class with the system clock.</summary>
    public BotFeaturePlugIn()
        : this(TimeProvider.System)
    {
    }

    /// <summary>Initializes a new instance of the <see cref="BotFeaturePlugIn"/> class with the supplied clock.</summary>
    /// <param name="timeProvider">The clock used for bot scheduling and presence rotation.</param>
    public BotFeaturePlugIn(TimeProvider timeProvider)
    {
        this._timeProvider = timeProvider ?? throw new ArgumentNullException(nameof(timeProvider));
    }

    /// <summary>
    /// The phase of a game server's single startup pass. The periodic task timer fires every second
    /// WITHOUT awaiting the previous invocation, so during the minutes-long generation/spawn further
    /// ticks arrive concurrently - they must neither re-enter the startup nor run the maintenance
    /// (e.g. the presence rotation) against a half-spawned population.
    /// </summary>
    private enum StartupPhase
    {
        /// <summary>The startup has not run yet.</summary>
        NotStarted = 0,

        /// <summary>The startup (generation and spawn) is in progress.</summary>
        InProgress = 1,

        /// <summary>The startup is done; the server is in maintenance mode.</summary>
        Done = 2,
    }

    /// <inheritdoc />
    public BotConfiguration? Configuration { get; set; }

    /// <summary>
    /// Gets the bot configuration of the given game context, so the bot handlers can read their
    /// admin-panel editable settings without being handed the plugin around (same shape as
    /// <see cref="BotResetHandler.GetResetConfiguration"/>).
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    /// <returns>The configuration, or <c>null</c> when the bot feature is not configured.</returns>
    public static BotConfiguration? GetConfiguration(IGameContext gameContext)
        => gameContext.FeaturePlugIns.GetPlugIn<BotFeaturePlugIn>()?.Configuration;

    /// <inheritdoc />
    public async ValueTask ExecuteTaskAsync(GameContext gameContext)
    {
        var state = this._states.GetOrAdd(
            gameContext,
            static (_, time) => new ServerState(time),
            this._timeProvider);
        var configuration = this.Configuration ??= CreateDefaultConfiguration();

        if (configuration.PurgeBots)
        {
            await this.PurgeAsync(gameContext, state, configuration).ConfigureAwait(false);
            return;
        }

        if (!configuration.Enabled)
        {
            // Switching the feature off takes effect right away instead of at the next restart: the
            // bots log out, and nothing is deleted. Re-checked on the following ticks, the feature may
            // get enabled again later - then the population is spawned from scratch.
            await this.StopBotsAsync(gameContext, state, "the bot feature was switched off").ConfigureAwait(false);
            return;
        }

        if (state.StartupState == (int)StartupPhase.Done)
        {
            await this.RunMaintenanceAsync(gameContext, state).ConfigureAwait(false);
            return;
        }

        if (this._timeProvider.GetUtcNow().UtcDateTime < state.NextRunUtc
            || Interlocked.CompareExchange(
                ref state.StartupState,
                (int)StartupPhase.InProgress,
                (int)StartupPhase.NotStarted) != (int)StartupPhase.NotStarted)
        {
            return;
        }

        try
        {
            await this.SpawnPopulationAsync(gameContext, state, configuration).ConfigureAwait(false);
        }
        finally
        {
            // Like before: the startup runs once, even when parts of it failed (the errors are
            // logged); the maintenance pass takes over from here.
            Interlocked.Exchange(ref state.StartupState, (int)StartupPhase.Done);
        }
    }

    /// <inheritdoc />
    public void ForceStart()
    {
        foreach (var state in this._states.Values)
        {
            state.NextRunUtc = this._timeProvider.GetUtcNow().UtcDateTime;
        }
    }

    /// <inheritdoc />
    public object CreateDefaultConfig()
    {
        return CreateDefaultConfiguration();
    }

    private static BotConfiguration CreateDefaultConfiguration()
    {
        return new BotConfiguration();
    }

    /// <summary>
    /// Stops every bot this server animates and puts it back to the state before the startup pass, so
    /// the population is spawned from scratch if the feature is switched on again. Nothing is deleted.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    /// <param name="state">The state of this server.</param>
    /// <param name="reason">The reason to log, if there was anything to stop.</param>
    private async ValueTask StopBotsAsync(GameContext gameContext, ServerState state, string reason)
    {
        if (state.Manager.BotCount == 0 && state.StartupState == (int)StartupPhase.NotStarted)
        {
            // The usual case of a server without bots - this runs on every tick, so it stays cheap.
            return;
        }

        // Take over the startup state machine, so the bots are not stopped while a startup pass is
        // still spawning them (it would spawn into the emptied manager afterwards).
        if (Interlocked.CompareExchange(
            ref state.StartupState,
            (int)StartupPhase.InProgress,
            (int)StartupPhase.Done) != (int)StartupPhase.Done
            && Interlocked.CompareExchange(
                ref state.StartupState,
                (int)StartupPhase.InProgress,
                (int)StartupPhase.NotStarted) != (int)StartupPhase.NotStarted)
        {
            // A startup pass is running; retried on one of the next ticks.
            return;
        }

        var logger = gameContext.LoggerFactory.CreateLogger(this.GetType().Name);
        using var scope = logger.BeginScope(gameContext);
        try
        {
            var stopped = state.Manager.BotCount;
            await state.Manager.StopAllAsync().ConfigureAwait(false);
            state.PendingRespawns.Clear();
            if (stopped > 0)
            {
                logger.LogInformation("Stopped {Stopped} bot(s): {Reason}.", stopped, reason);
            }
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Failed to stop the bots.");
        }
        finally
        {
            Interlocked.Exchange(ref state.StartupState, (int)StartupPhase.NotStarted);
        }
    }

    /// <summary>
    /// Persists the current configuration back to its <see cref="PlugInConfiguration"/> row, so a
    /// programmatic change (e.g. clearing the reset flag) survives a restart.
    /// </summary>
    private async ValueTask<bool> PersistConfigurationAsync(GameContext gameContext, BotConfiguration configuration, ILogger logger)
    {
        try
        {
            // Load the configuration through a fresh context so the PlugInConfiguration entity is tracked
            // and the change is actually persisted - the in-memory cached config graph is not tracked.
            using var context = gameContext.PersistenceContextProvider.CreateNewContext();
            var typeId = typeof(BotFeaturePlugIn).GUID;
            var configurations = await context.GetAsync<GameConfiguration>().ConfigureAwait(false);
            var currentConfigId = gameContext.Configuration.GetId();
            var gameConfiguration = configurations.FirstOrDefault(c => c.GetId() == currentConfigId)
                ?? configurations.FirstOrDefault();
            var entity = gameConfiguration?.PlugInConfigurations.FirstOrDefault(c => c.TypeId == typeId);
            if (entity is null)
            {
                logger.LogWarning("Could not find the bot plugin configuration row to persist.");
                return false;
            }

            entity.SetConfiguration(configuration, gameContext.PlugInManager.CustomConfigReferenceHandler);
            return await context.SaveChangesAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Failed to persist the bot plugin configuration.");
            return false;
        }
    }

    /// <summary>
    /// The bot feature's state of ONE game server: its own share of the population, its own bots, and
    /// its own startup and maintenance schedule (see <see cref="_states"/>).
    /// </summary>
    private sealed class ServerState(TimeProvider timeProvider)
    {
        /// <summary>
        /// The <see cref="StartupPhase"/> of this server, as a raw <see cref="int"/>: it is transitioned
        /// with <see cref="Interlocked"/>, which has no overload for arbitrary enum types, so the field
        /// stays an <see cref="int"/> and the phase constants are cast at the call sites.
        /// </summary>
        private int _startupState;

        /// <summary>
        /// 1 while a maintenance pass runs, so the next timer tick doesn't start a second one in
        /// parallel. Interlocked-updated, hence a field.
        /// </summary>
        private int _maintenanceRunning;

        /// <summary>
        /// Gets the bots this server animates.
        /// </summary>
        public BotManager Manager { get; } = new();

        /// <summary>
        /// Gets the bots whose spawn failed - the account may not be generated yet (another game server
        /// is generating the population), or a respawn after the master evolution did not go through.
        /// Retried on the following maintenance passes.
        /// </summary>
        public ConcurrentQueue<(string Login, byte Slot)> PendingRespawns { get; } = new();

        /// <summary>Gets the reusable scratch list owned by the running maintenance pass.</summary>
        public List<(string Login, byte Slot)> OfflineCandidates { get; } = new();

        /// <summary>
        /// Gets or sets the share of the bot population which this server animates.
        /// </summary>
        public BotServerPartition? Partition { get; set; }

        /// <summary>
        /// Gets or sets the time of this server's (single) startup pass.
        /// </summary>
        public DateTime NextRunUtc { get; set; } = timeProvider.GetUtcNow().UtcDateTime + StartupDelay;

        /// <summary>
        /// Gets or sets the time of this server's next maintenance pass.
        /// </summary>
        public DateTime NextMaintenanceUtc { get; set; } = timeProvider.GetUtcNow().UtcDateTime + (2 * StartupDelay);

        /// <summary>
        /// Gets or sets the time of this server's next bot party re-formation.
        /// </summary>
        public DateTime NextPartyReformUtc { get; set; } = timeProvider.GetUtcNow().UtcDateTime + PartyReformInterval;

        /// <summary>
        /// Gets a reference to the startup state, for the interlocked transitions of the startup pass.
        /// </summary>
        public ref int StartupState => ref this._startupState;

        /// <summary>
        /// Gets a reference to the maintenance flag, for the interlocked guard of the maintenance pass.
        /// </summary>
        public ref int MaintenanceRunning => ref this._maintenanceRunning;
    }
}
