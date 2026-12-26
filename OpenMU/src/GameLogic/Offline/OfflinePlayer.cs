// <copyright file="OfflinePlayer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Offline;

using System.Collections.Concurrent;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// An offline player that continues leveling after the real client disconnects.
/// </summary>
public class OfflinePlayer : Player
{
    private const int RepeatedKillThreshold = 2;

    private static readonly TimeSpan AggressionMemory = TimeSpan.FromMinutes(5);
    private static readonly TimeSpan RevengeDuration = TimeSpan.FromMinutes(3);
    private static readonly TimeSpan DeathSiteAvoidanceDuration = TimeSpan.FromMinutes(10);
    private static readonly TimeSpan DeathCountMemory = TimeSpan.FromMinutes(30);

    private readonly ConcurrentDictionary<string, DeathRecord> _deathsByKiller = new();
    private readonly object _intelligenceSync = new();

    private OfflinePlayerMuHelper? _intelligence;
    private Task? _intelligenceDisposeTask;
    private bool _intelligenceStopped;
    private volatile Aggression? _aggression;
    private volatile RevengeState? _revenge;
    private volatile DeathSite? _deathSiteToAvoid;

    /// <summary>
    /// Initializes a new instance of the <see cref="OfflinePlayer"/> class.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    public OfflinePlayer(IGameContext gameContext)
        : this(gameContext, null)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="OfflinePlayer"/> class.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    /// <param name="timeProvider">The optional time provider for virtual clock testing.</param>
    public OfflinePlayer(IGameContext gameContext, TimeProvider? timeProvider)
        : base(gameContext, timeProvider)
    {
        this.LastAttackUtc = this.UtcNow;
    }

    /// <summary>
    /// Gets the login name this offline player belongs to.
    /// </summary>
    public string? AccountLoginName => this.Account?.LoginName;

    /// <summary>
    /// Gets the start timestamp of the offline session.
    /// </summary>
    public DateTime StartTimestamp { get; internal set; }

    /// <summary>
    /// Gets or sets the position the intelligence hunts around.
    /// </summary>
    public Point HuntingOrigin { get; set; }

    /// <summary>
    /// Gets a value indicating whether the player should keep playing after dying and respawning.
    /// </summary>
    public virtual bool RespawnAndContinue => false;

    /// <summary>
    /// Gets or sets the instance-scoped session lease assigned by <see cref="OfflinePlayerManager"/>.
    /// </summary>
    internal OfflineSessionLease? SessionLease { get; set; }

    /// <summary>
    /// Gets actions queued from outside the AI tick (e.g. skill learning on level-up).
    /// </summary>
    internal ConcurrentQueue<Func<ValueTask>> PendingBotActions { get; } = new();

    /// <summary>
    /// Gets the player who most recently attacked this bot (self-defense target), if the aggression
    /// is recent enough and the aggressor is still a viable target.
    /// </summary>
    internal Player? RecentAggressor
    {
        get
        {
            if (this._aggression is { } aggression
                && this.UtcNow - aggression.AtUtc <= AggressionMemory
                && aggression.Aggressor.IsAlive
                && !aggression.Aggressor.IsAtSafezone())
            {
                return aggression.Aggressor;
            }

            return null;
        }
    }

    /// <summary>
    /// Gets or sets the pending party invitation from a player.
    /// </summary>
    internal Bots.PendingPartyInvite? PendingPartyInvite { get; set; }

    /// <summary>
    /// Gets or sets a value indicating whether the bot is currently on a shopping trip.
    /// </summary>
    internal bool IsOnShoppingTrip { get; set; }

    /// <summary>
    /// Gets or sets a value indicating whether the bot is currently walking to a buff NPC.
    /// </summary>
    internal bool IsOnBuffTrip { get; set; }

    /// <summary>
    /// Gets a value indicating whether a revenge against a player killer is pending or armed.
    /// </summary>
    internal bool HasRevengeIntent => this._revenge is not null;

    /// <summary>
    /// Gets or sets the time the character last struck something.
    /// </summary>
    internal DateTime LastAttackUtc { get; set; }

    /// <summary>
    /// Initializes the offline player by loading the account fresh from the database.
    /// </summary>
    /// <param name="loginName">The account login name.</param>
    /// <param name="characterName">The character name to continue with.</param>
    /// <returns><c>true</c> if successfully started.</returns>
    public async ValueTask<bool> InitializeAsync(string loginName, string characterName)
    {
        try
        {
            var now = this.UtcNow;
            this.StartTimestamp = now;
            this.LastAttackUtc = now;

            var account = await this.PersistenceContext.GetAccountByLoginNameAsync(loginName).ConfigureAwait(false);
            if (account is null)
            {
                this.Logger.LogError("Failed to load account {LoginName} for offline session.", loginName);
                return false;
            }

            var character = account.Characters?.FirstOrDefault(c => c.Name == characterName);
            if (character is null)
            {
                this.Logger.LogError(
                    "Character {CharacterName} not found in account {LoginName}.",
                    characterName,
                    loginName);
                return false;
            }

            this.Account = account;
            await this.AdvanceToCharacterSelectionStateAsync().ConfigureAwait(false);
            await this.SetupCharacterAsync(character).ConfigureAwait(false);
            await this.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);

            this.HuntingOrigin = this.Position;
            this.StartIntelligence();

            this.Logger.LogDebug(
                "Offline player started for character {CharacterName} on map {Map} at {Position}.",
                character.Name,
                character.CurrentMap?.Name,
                this.Position);
            return true;
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Failed to initialize offline player for {LoginName}.", loginName);
            return false;
        }
    }

    /// <summary>
    /// Stops the offline player and removes it from the world.
    /// </summary>
    public virtual async ValueTask StopAsync()
    {
        await this.DisconnectAndWaitAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Registers a player who attacked this bot, so the combat AI can defend itself.
    /// </summary>
    /// <param name="aggressor">The player who attacked this bot.</param>
    internal void RegisterAggressor(Player aggressor)
    {
        this._aggression = new Aggression(aggressor, this.UtcNow);
    }

    /// <summary>
    /// Registers that a human player killed this bot.
    /// </summary>
    /// <param name="killer">The player who killed this bot.</param>
    internal void RegisterDeathByPlayer(Player killer)
    {
        if (this.CurrentMap?.Definition is not { } deathMap)
        {
            return;
        }

        var now = this.UtcNow;
        var deathPosition = this.Position;
        var record = this._deathsByKiller.AddOrUpdate(
            killer.Name,
            _ => new DeathRecord(1, now),
            (_, existing) => now - existing.LastDeathUtc > DeathCountMemory
                ? new DeathRecord(1, now)
                : new DeathRecord(existing.Count + 1, now));

        if (record.Count >= RepeatedKillThreshold)
        {
            this._revenge = null;
            this._deathSiteToAvoid = new DeathSite(deathPosition, deathMap, now + DeathSiteAvoidanceDuration);
            this.Logger.LogInformation(
                "Bot '{Name}' was killed by '{Killer}' again; avoiding area around {Position}.",
                this.Name,
                killer.Name,
                deathPosition);
            return;
        }

        this._revenge = new RevengeState(killer, deathPosition, deathMap, null);
    }

    /// <summary>
    /// Arms a pending revenge once the bot respawned.
    /// </summary>
    internal void ArmRevengeAfterRespawn()
    {
        if (this._revenge is not { ExpiresAtUtc: null } revenge)
        {
            return;
        }

        if (!object.Equals(this.CurrentMap?.Definition, revenge.DeathMap))
        {
            this._revenge = null;
            return;
        }

        this._revenge = revenge with { ExpiresAtUtc = this.UtcNow + RevengeDuration };
        this.RegisterAggressor(revenge.Killer);
        this.Logger.LogInformation(
            "Bot '{Name}' returns to avenge its death against '{Killer}'.",
            this.Name,
            revenge.Killer.Name);
    }

    /// <summary>
    /// Gets the destination of an armed, still running revenge.
    /// </summary>
    /// <param name="currentMap">The map the bot is currently on.</param>
    /// <param name="deathSite">The place of the bot's death to march back to.</param>
    /// <returns><c>true</c> if a revenge is active and <paramref name="deathSite"/> was set.</returns>
    internal bool TryGetRevengeDestination(GameMapDefinition currentMap, out Point deathSite)
    {
        deathSite = default;
        if (this._revenge is not { ExpiresAtUtc: { } expiresAt } revenge)
        {
            return false;
        }

        if (this.UtcNow > expiresAt)
        {
            this.ExpireRevenge("it timed out before the bot reached the death site");
            return false;
        }

        if (!object.Equals(currentMap, revenge.DeathMap))
        {
            this.ExpireRevenge("the bot left the map it died on");
            return false;
        }

        deathSite = revenge.DeathPosition;
        return true;
    }

    /// <summary>
    /// Ends an active revenge and returns the bot to its normal routine.
    /// </summary>
    /// <param name="reason">Why the revenge ended, for the log.</param>
    internal void ExpireRevenge(string reason)
    {
        if (this._revenge is { } revenge)
        {
            this._revenge = null;
            this.Logger.LogInformation(
                "Bot '{Name}' revenge against '{Killer}' ended: {Reason}.",
                this.Name,
                revenge.Killer.Name,
                reason);
        }
    }

    /// <summary>
    /// Gets the death site the bot should keep away from when picking a hunting ground.
    /// </summary>
    /// <param name="currentMap">The map the bot is currently on.</param>
    /// <param name="deathSite">The place of the repeated deaths.</param>
    /// <returns><c>true</c> if an avoidance is active on the given map.</returns>
    internal bool TryGetDeathSiteToAvoid(GameMapDefinition currentMap, out Point deathSite)
    {
        deathSite = default;
        if (this._deathSiteToAvoid is not { } site
            || this.UtcNow > site.AvoidUntilUtc
            || !object.Equals(currentMap, site.Map))
        {
            return false;
        }

        deathSite = site.Position;
        return true;
    }

    /// <summary>
    /// Executes and removes all queued <see cref="PendingBotActions"/>.
    /// </summary>
    internal async ValueTask DrainPendingBotActionsAsync()
    {
        while (this.PendingBotActions.TryDequeue(out var action))
        {
            try
            {
                await action().ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this.Logger.LogError(ex, "Queued bot action failed for {Account}.", this.AccountLoginName);
            }
        }
    }

    /// <summary>
    /// Called when an AI tick of this player finished without an exception.
    /// </summary>
    internal virtual void OnAiTickSucceeded()
    {
    }

    /// <summary>
    /// Called when an AI tick of this player threw.
    /// </summary>
    internal virtual void OnAiTickFailed()
    {
    }

    /// <inheritdoc />
    protected override async ValueTask InternalDisconnectAsync()
    {
        await this.DisposeIntelligenceAsync().ConfigureAwait(false);
        await base.InternalDisconnectAsync().ConfigureAwait(false);
    }

    /// <inheritdoc />
    protected override async ValueTask DisposeAsyncCore()
    {
        await this.DisposeIntelligenceAsync().ConfigureAwait(false);
        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    /// <inheritdoc />
    protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer()
        => new OfflineViewPlugInContainer(this);

    /// <summary>
    /// Starts the intelligence which drives this offline player.
    /// </summary>
    protected virtual void StartIntelligence()
    {
        lock (this._intelligenceSync)
        {
            if (this._intelligenceStopped
                || this._intelligence is not null
                || this.IsDisposing
                || this.IsDisposed
                || this.PlayerState.CurrentState.IsDisconnectedOrFinished())
            {
                return;
            }

            this._intelligence = new OfflinePlayerMuHelper(this, this.TimeProvider);
            this._intelligence.Start();
        }
    }

    private ValueTask DisposeIntelligenceAsync()
    {
        OfflinePlayerMuHelper? intelligence;
        TaskCompletionSource completion;
        lock (this._intelligenceSync)
        {
            this._intelligenceStopped = true;
            if (this._intelligenceDisposeTask is { } existingTask)
            {
                return new ValueTask(existingTask);
            }

            intelligence = this._intelligence;
            this._intelligence = null;
            if (intelligence is null)
            {
                return ValueTask.CompletedTask;
            }

            completion = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            this._intelligenceDisposeTask = completion.Task;
        }

        return this.DisposeIntelligenceCoreAsync(intelligence, completion);
    }

    private async ValueTask DisposeIntelligenceCoreAsync(
        OfflinePlayerMuHelper intelligence,
        TaskCompletionSource completion)
    {
        try
        {
            await intelligence.DisposeAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.Logger.LogError(
                ex,
                "Error disposing intelligence for offline player {AccountLoginName}.",
                this.AccountLoginName);
        }
        finally
        {
            completion.TrySetResult();
        }
    }

    private async ValueTask AdvanceToCharacterSelectionStateAsync()
    {
        await this.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.LoginScreen).ConfigureAwait(false);
        await this.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.Authenticated).ConfigureAwait(false);
        await this.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.CharacterSelection).ConfigureAwait(false);
    }

    private async ValueTask SetupCharacterAsync(Character character)
    {
        await this.GameContext.AddPlayerAsync(this).ConfigureAwait(false);
        await this.SetSelectedCharacterAsync(character).ConfigureAwait(false);
    }

    private sealed record DeathRecord(int Count, DateTime LastDeathUtc);

    private sealed record RevengeState(
        Player Killer,
        Point DeathPosition,
        GameMapDefinition DeathMap,
        DateTime? ExpiresAtUtc);

    private sealed record DeathSite(Point Position, GameMapDefinition Map, DateTime AvoidUntilUtc);

    private sealed record Aggression(Player Aggressor, DateTime AtUtc);
}
