// <copyright file="OfflinePlayerManager.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Offline;

using System.Threading;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.Views.Login;

/// <summary>Serializes handovers per account; only a fully initialized offline owner is observable.</summary>
public sealed class OfflinePlayerManager
{
    private readonly object _sync = new();
    private readonly Dictionary<string, Lane> _lanes = new(StringComparer.OrdinalIgnoreCase);
    private long _nextGeneration;
    private volatile bool _closed;

    /// <summary>Gets a snapshot of the fully registered sessions.</summary>
    public IReadOnlyCollection<OfflinePlayer> OfflinePlayers
    {
        get
        {
            lock (this._sync)
            {
                return this._lanes.Values.Select(x => x.ActivePlayer).OfType<OfflinePlayer>().ToArray();
            }
        }
    }

    /// <summary>Gets the number of accounts owning a transition or a published session.</summary>
    internal int TrackedAccountGateCount
    {
        get
        {
            lock (this._sync)
            {
                return this._lanes.Count;
            }
        }
    }

    /// <summary>Gets or sets the factory used to construct offline player instances.</summary>
    internal Func<IGameContext, OfflinePlayer> OfflinePlayerFactory { get; set; }
        = static gameContext => new OfflinePlayer(gameContext);

    /// <summary>Reopens offline admission after the server completed its previous drain.</summary>
    public void OpenAdmission() => this._closed = false;

    /// <summary>Refuses new transfers and joins both starting and published generations.</summary>
    /// <returns>The completion of all account teardowns.</returns>
    public async ValueTask CloseAndDrainAsync()
    {
        string[] keys;
        lock (this._sync)
        {
            this._closed = true;
            keys = this._lanes.Keys.ToArray();
        }

        await Task.WhenAll(keys.Select(key => this.StopAsync(key).AsTask())).ConfigureAwait(false);
    }

    /// <summary>Transfers the character after the client's final disconnect callbacks have completed.</summary>
    /// <param name="realPlayer">The outgoing owner.</param>
    /// <param name="loginName">The authenticated account.</param>
    /// <returns>True if the initialized replacement became visible.</returns>
    public ValueTask<bool> StartAsync(Player realPlayer, string loginName)
        => string.IsNullOrWhiteSpace(loginName) ? ValueTask.FromResult(false)
            : this.WithLaneAsync(loginName, lane => this.StartWithoutPacketLockAsync(lane, realPlayer, loginName));

    /// <summary>Stops the current owner and joins its final save.</summary>
    /// <param name="loginName">The authenticated account.</param>
    public async ValueTask StopAsync(string loginName)
    {
        if (!string.IsNullOrWhiteSpace(loginName))
        {
            await this.WithLaneAsync(loginName, lane => this.StopInsideAsync(lane, null)).ConfigureAwait(false);
        }
    }

    /// <summary>Returns whether a fully initialized owner is available.</summary>
    /// <param name="loginName">The account name.</param>
    /// <returns>Whether an offline owner has been published.</returns>
    public bool IsActive(string loginName) => this.TryGetPlayer(loginName, out _);

    /// <summary>Gets the published owner without exposing a starting sentinel.</summary>
    /// <param name="loginName">The authenticated account.</param>
    /// <param name="player">The published owner, if present.</param>
    /// <returns>Whether the account currently has an offline owner.</returns>
    public bool TryGetPlayer(string loginName, out OfflinePlayer? player)
    {
        lock (this._sync)
        {
            player = this._lanes.GetValueOrDefault(loginName.Trim())?.ActivePlayer;
            return player is not null;
        }
    }

    /// <summary>Stops only the generation identified by the lease.</summary>
    /// <param name="lease">The owner to stop.</param>
    /// <returns>Whether the expected owner was stopped.</returns>
    internal ValueTask<bool> StopAsync(OfflineSessionLease lease)
        => this.WithLaneAsync(lease.NormalizedAccountKey, lane => this.StopInsideAsync(lane, lease.Player));

    /// <summary>Stops an offline instance without affecting its successor.</summary>
    /// <param name="instance">The owner to stop.</param>
    /// <returns>Whether it was still active.</returns>
    internal ValueTask<bool> StopInstanceAsync(OfflinePlayer instance)
        => instance.SessionLease is { } lease ? this.StopAsync(lease) : ValueTask.FromResult(false);

    /// <summary>Runs login ownership changes on the same lane as offline start and stop.</summary>
    /// <typeparam name="T">The operation result.</typeparam>
    /// <param name="key">The authenticated account key.</param>
    /// <param name="work">The scoped account operation.</param>
    /// <returns>The completed operation result.</returns>
    internal ValueTask<T> ExecuteAccountTransitionAsync<T>(string key, Func<IAccountTransitionScope, ValueTask<T>> work)
        => this.WithLaneAsync(key, lane => this._closed
            ? ValueTask.FromException<T>(new InvalidOperationException("Server admission is closed."))
            : work(lane));

    private static async ValueTask RefundInitialZenCostAsync(
        Player realPlayer,
        string loginName,
        string characterName,
        int initialCost,
        bool disconnectedRealPlayer)
    {
        if (initialCost <= 0)
        {
            return;
        }

        if (!disconnectedRealPlayer && realPlayer.SelectedCharacter?.Inventory is not null
            && realPlayer.TryAddMoney(initialCost))
        {
            return;
        }

        try
        {
            using var context = realPlayer.GameContext.PersistenceContextProvider.CreateNewPlayerContext(
                realPlayer.GameContext.Configuration);
            var account = await context.GetAccountByLoginNameAsync(loginName).ConfigureAwait(false);
            var character = account?.Characters.FirstOrDefault(c => c.Name == characterName);
            if (character?.Inventory is { } inventory)
            {
                var maxMoney = realPlayer.GameContext.Configuration.MaximumInventoryMoney;
                inventory.Money = (int)Math.Min((long)inventory.Money + initialCost, maxMoney);
                await context.SaveChangesAsync().ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            realPlayer.Logger.LogError(
                ex,
                "Failed to refund {Cost} Zen to {LoginName}/{CharacterName}.",
                initialCost,
                loginName,
                characterName);
        }
    }

    private static int CalculateInitialZenCost(Player player)
    {
        var config = player.GameContext.FeaturePlugIns.GetPlugIn<MuHelperFeaturePlugIn>()?.Configuration
                     ?? new MuHelperConfiguration();

        var costPerStage = config.CostPerStage.FirstOrDefault();
        if (costPerStage <= 0)
        {
            return 0;
        }

        var totalLevel = (long)player.Level + (long)(player.Attributes?[Stats.MasterLevel] ?? 0);
        var cost = (long)costPerStage * totalLevel;
        if (cost <= 0)
        {
            return 0;
        }

        // The money storage is 32 bit; a cost above its range must not wrap around into a negative
        // (or small) price. Such a cost is capped, which means the player can only pay it with the
        // maximum possible amount - the removal itself still fails when he does not own that much.
        return (int)Math.Min(cost, int.MaxValue);
    }

    private async ValueTask<T> WithLaneAsync<T>(string name, Func<Lane, ValueTask<T>> work)
    {
        var key = name.Trim();
        Lane lane;
        lock (this._sync)
        {
            if (!this._lanes.TryGetValue(key, out lane!))
            {
                lane = new Lane(this, key);
                this._lanes.Add(key, lane);
            }

            lane.Users++;
        }

        await lane.Mutex.WaitAsync().ConfigureAwait(false);
        try
        {
            return await work(lane).ConfigureAwait(false);
        }
        finally
        {
            lane.Mutex.Release();
            lock (this._sync)
            {
                if (--lane.Users == 0 && lane.ActivePlayer is null)
                {
                    this._lanes.Remove(key);
                    lane.Mutex.Dispose();
                }
            }
        }
    }

    private ValueTask<bool> StartWithoutPacketLockAsync(Lane lane, Player player, string loginName)
    {
        // The lane is already reserved before the command returns, including when another login is queued.
        var completion = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
        DeferredAction.Start(async () =>
        {
            try
            {
                completion.SetResult(await this.StartInsideAsync(lane, player, loginName).ConfigureAwait(false));
            }
            catch (Exception exception)
            {
                completion.SetException(exception);
            }
        });
        return new ValueTask<bool>(completion.Task);
    }

    private (string? Name, int Fee) PrepareHandover(Player player, string loginName)
    {
        if (this._closed || player.PlayerState.CurrentState.IsDisconnectedOrFinished()
            || !string.Equals(player.Account?.LoginName, loginName, StringComparison.OrdinalIgnoreCase)
            || player.SelectedCharacter?.Name is not { Length: > 0 } name)
        {
            return (null, 0);
        }

        var fee = CalculateInitialZenCost(player);
        return fee > 0 && !player.TryRemoveMoney(fee) ? (null, 0) : (name, fee);
    }

    private async ValueTask<bool> StartInsideAsync(Lane lane, Player realPlayer, string loginName)
    {
        if (this._closed || lane.ActivePlayer is not null)
        {
            return false;
        }

        var (name, fee) = await realPlayer.RunPersistenceExclusiveAsync(
            () => ValueTask.FromResult(this.PrepareHandover(realPlayer, loginName))).ConfigureAwait(false);
        if (name is null)
        {
            return false;
        }

        var loginKey = realPlayer.Account?.LoginName ?? loginName;
        var disconnected = false;
        var loginSlotAcquired = false;
        OfflinePlayer? ghost = null;
        try
        {
            await realPlayer.InvokeViewPlugInAsync<ILogoutPlugIn>(p => p.LogoutAsync(LogoutType.CloseGame))
                .ConfigureAwait(false);
            await realPlayer.DisconnectAndWaitAsync().ConfigureAwait(false);
            disconnected = realPlayer.PlayerState.CurrentState == PlayerState.Finished;
            if (!disconnected)
            {
                return false;
            }

            // The network disconnect callback already released the login server slot and its DB context.
            await realPlayer.DisposeAsync().ConfigureAwait(false);
            if (this._closed)
            {
                return false;
            }

            var (slotOk, acquiredSlot) = await TryAcquireLoginSlotAsync(realPlayer, loginKey).ConfigureAwait(false);
            loginSlotAcquired = acquiredSlot;
            if (!slotOk)
            {
                return false;
            }

            ghost = this.OfflinePlayerFactory(realPlayer.GameContext);
            var generation = Interlocked.Increment(ref this._nextGeneration);
            ghost.SessionLease = new OfflineSessionLease(lane.NormalizedAccountKey, generation, ghost);
            if (!await ghost.InitializeAsync(loginName, name).ConfigureAwait(false))
            {
                return false;
            }

            lock (this._sync)
            {
                if (!this._closed)
                {
                    lane.ActivePlayer = ghost;
                    lane.LoginSlotKey = loginSlotAcquired ? loginKey : null;
                }
            }

            return lane.ActivePlayer is not null;
        }
        finally
        {
            if (lane.ActivePlayer is null)
            {
                await RollbackStartAsync(
                        realPlayer,
                        ghost,
                        loginName,
                        name,
                        fee,
                        disconnected,
                        loginSlotAcquired ? loginKey : null)
                    .ConfigureAwait(false);
            }
        }
    }

    private static async ValueTask<(bool Succeeded, bool AcquiredSlot)> TryAcquireLoginSlotAsync(
        Player realPlayer,
        string loginKey)
    {
        if (realPlayer.IsTemplatePlayer || realPlayer.GameContext is not IGameServerContext serverContext)
        {
            return (true, false);
        }

        var acquired = await serverContext.LoginServer
            .TryLoginAsync(loginKey, serverContext.Id)
            .ConfigureAwait(false);
        return (acquired, acquired);
    }

    private static async ValueTask RollbackStartAsync(
        Player realPlayer,
        OfflinePlayer? ghost,
        string loginName,
        string characterName,
        int fee,
        bool disconnected,
        string? acquiredLoginSlotKey)
    {
        if (ghost is not null)
        {
            await SafeStopAndDisposeGhostAsync(ghost).ConfigureAwait(false);
        }

        if (acquiredLoginSlotKey is not null)
        {
            await TryReleaseLoginSlotAsync(realPlayer.GameContext, realPlayer.Logger, acquiredLoginSlotKey)
                .ConfigureAwait(false);
        }

        await RefundInitialZenCostAsync(realPlayer, loginName, characterName, fee, disconnected).ConfigureAwait(false);
    }

    private static async ValueTask SafeStopAndDisposeGhostAsync(OfflinePlayer ghost)
    {
        try
        {
            await ghost.StopAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            ghost.Logger.LogError(
                ex,
                "Error stopping rollback offline player for {AccountLoginName}.",
                ghost.AccountLoginName);
        }

        try
        {
            await ghost.DisposeAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            ghost.Logger.LogError(
                ex,
                "Error disposing rollback offline player for {AccountLoginName}.",
                ghost.AccountLoginName);
        }
    }

    private static async ValueTask TryReleaseLoginSlotAsync(
        IGameContext gameContext,
        ILogger logger,
        string loginKey)
    {
        if (gameContext is not IGameServerContext serverContext)
        {
            return;
        }

        try
        {
            await serverContext.LoginServer.LogOffAsync(loginKey, serverContext.Id).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            logger.LogError(
                ex,
                "Failed to release login server slot for offline account {LoginKey}.",
                loginKey);
        }
    }

    private async ValueTask<bool> StopInsideAsync(Lane lane, OfflinePlayer? expected)
    {
        if (lane.ActivePlayer is not { } owner || (expected is not null && !ReferenceEquals(expected, owner)))
        {
            return false;
        }

        try
        {
            await owner.StopAsync().ConfigureAwait(false);
        }
        finally
        {
            try
            {
                await owner.DisposeAsync().ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                owner.Logger.LogError(
                    ex,
                    "Error disposing offline player {AccountLoginName} during stop.",
                    owner.AccountLoginName);
            }

            string? loginSlotKey;
            lock (this._sync)
            {
                loginSlotKey = lane.LoginSlotKey;
                lane.LoginSlotKey = null;
                if (ReferenceEquals(lane.ActivePlayer, owner))
                {
                    lane.ActivePlayer = null;
                }
            }

            if (loginSlotKey is not null)
            {
                await TryReleaseLoginSlotAsync(owner.GameContext, owner.Logger, loginSlotKey).ConfigureAwait(false);
            }
        }

        return true;
    }

    private sealed class Lane(OfflinePlayerManager manager, string key) : IAccountTransitionScope
    {
        public string NormalizedAccountKey { get; } = key;

        public SemaphoreSlim Mutex { get; } = new(1, 1);

        public int Users { get; set; }

        public OfflinePlayer? ActivePlayer { get; set; }

        public string? LoginSlotKey { get; set; }

        public ValueTask<bool> StopActiveAsync() => manager.StopInsideAsync(this, null);
    }
}
