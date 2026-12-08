// <copyright file="OfflinePlayerManager.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Offline;

using System.Collections.Concurrent;
using System.Threading;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.Views.Login;

/// <summary>
/// Manages active <see cref="OfflinePlayer"/> sessions behind a per-account single-flight transition gate.
/// </summary>
public sealed class OfflinePlayerManager
{
    private readonly ConcurrentDictionary<string, OfflinePlayer> _activePlayers = new(StringComparer.Ordinal);
    private readonly Dictionary<string, AccountTransitionGate> _accountGates = new(StringComparer.Ordinal);
    private readonly object _gateTableLock = new();
    private readonly TimeProvider? _timeProvider;
    private long _nextGeneration;

    /// <summary>
    /// Initializes a new instance of the <see cref="OfflinePlayerManager"/> class.
    /// </summary>
    public OfflinePlayerManager()
        : this(null)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="OfflinePlayerManager"/> class.
    /// </summary>
    /// <param name="timeProvider">The optional time provider for created offline sessions.</param>
    public OfflinePlayerManager(TimeProvider? timeProvider)
    {
        this._timeProvider = timeProvider;
    }

    /// <summary>
    /// Gets a snapshot of all currently active and fully initialized offline players.
    /// </summary>
    public IReadOnlyCollection<OfflinePlayer> OfflinePlayers
        => this._activePlayers.Values.ToList();

    /// <summary>
    /// Gets the count of currently tracked per-account transition gates (for diagnostics and leak verification).
    /// </summary>
    internal int TrackedAccountGateCount
    {
        get
        {
            lock (this._gateTableLock)
            {
                return this._accountGates.Count;
            }
        }
    }

    /// <summary>
    /// Starts an offline player session by atomically disconnecting and saving the real player
    /// before initializing and publishing the offline instance under the per-account gate.
    /// </summary>
    /// <param name="realPlayer">The real player who typed the command.</param>
    /// <param name="loginName">The pre-validated account login name.</param>
    /// <returns><c>true</c> if the offline session was started successfully.</returns>
    public async ValueTask<bool> StartAsync(Player realPlayer, string loginName)
    {
        if (string.IsNullOrWhiteSpace(loginName))
        {
            return false;
        }

        var characterName = realPlayer.SelectedCharacter?.Name;
        if (string.IsNullOrEmpty(characterName))
        {
            return false;
        }

        var normalizedKey = OfflineSessionLease.NormalizeAccountKey(loginName);
        var gate = this.AcquireGateReference(normalizedKey);
        await gate.Mutex.WaitAsync().ConfigureAwait(false);
        try
        {
            return await this.StartInsideGateAsync(gate, realPlayer, loginName, characterName).ConfigureAwait(false);
        }
        finally
        {
            gate.Mutex.Release();
            this.ReleaseGateReference(gate);
        }
    }

    /// <summary>
    /// Stops and removes the offline session for the given account if one exists.
    /// </summary>
    /// <param name="loginName">The account login name.</param>
    public async ValueTask StopAsync(string loginName)
    {
        if (string.IsNullOrWhiteSpace(loginName))
        {
            return;
        }

        var normalizedKey = OfflineSessionLease.NormalizeAccountKey(loginName);
        var gate = this.AcquireGateReference(normalizedKey);
        await gate.Mutex.WaitAsync().ConfigureAwait(false);
        try
        {
            await this.StopGateActivePlayerAsync(gate, expectedLease: null, expectedInstance: null)
                .ConfigureAwait(false);
        }
        finally
        {
            gate.Mutex.Release();
            this.ReleaseGateReference(gate);
        }
    }

    /// <summary>
    /// Returns whether an offline player session is currently active for <paramref name="loginName"/>.
    /// </summary>
    /// <param name="loginName">The account login name.</param>
    /// <returns><c>true</c> if an active session exists; otherwise <c>false</c>.</returns>
    public bool IsActive(string loginName)
    {
        if (string.IsNullOrWhiteSpace(loginName))
        {
            return false;
        }

        return this._activePlayers.ContainsKey(OfflineSessionLease.NormalizeAccountKey(loginName));
    }

    /// <summary>
    /// Tries to get the active offline player for the given account login name.
    /// </summary>
    /// <param name="loginName">The account login name.</param>
    /// <param name="player">The offline player, if found.</param>
    /// <returns><c>true</c> if an active session exists; otherwise <c>false</c>.</returns>
    public bool TryGetPlayer(string loginName, out OfflinePlayer? player)
    {
        if (string.IsNullOrWhiteSpace(loginName))
        {
            player = null;
            return false;
        }

        return this._activePlayers.TryGetValue(OfflineSessionLease.NormalizeAccountKey(loginName), out player);
    }

    /// <summary>
    /// Stops the offline session only if the active session matches <paramref name="lease"/>.
    /// Prevents delayed self-stop tasks of a retired generation from killing a newer session.
    /// </summary>
    /// <param name="lease">The instance-scoped session lease.</param>
    /// <returns><c>true</c> if the matching generation was still active and got stopped.</returns>
    internal async ValueTask<bool> StopAsync(OfflineSessionLease lease)
    {
        ArgumentNullException.ThrowIfNull(lease);
        var gate = this.AcquireGateReference(lease.NormalizedAccountKey);
        await gate.Mutex.WaitAsync().ConfigureAwait(false);
        try
        {
            return await this.StopGateActivePlayerAsync(gate, expectedLease: lease, expectedInstance: null)
                .ConfigureAwait(false);
        }
        finally
        {
            gate.Mutex.Release();
            this.ReleaseGateReference(gate);
        }
    }

    /// <summary>
    /// Stops the offline session only if the active session is the exact <paramref name="playerInstance"/>.
    /// </summary>
    /// <param name="playerInstance">The offline player instance requesting self-stop.</param>
    /// <returns><c>true</c> if the instance matched and was stopped.</returns>
    internal async ValueTask<bool> StopInstanceAsync(OfflinePlayer playerInstance)
    {
        ArgumentNullException.ThrowIfNull(playerInstance);
        if (playerInstance.SessionLease is { } lease)
        {
            return await this.StopAsync(lease).ConfigureAwait(false);
        }

        var loginName = playerInstance.Account?.LoginName;
        if (string.IsNullOrWhiteSpace(loginName))
        {
            return false;
        }

        var normalizedKey = OfflineSessionLease.NormalizeAccountKey(loginName);
        var gate = this.AcquireGateReference(normalizedKey);
        await gate.Mutex.WaitAsync().ConfigureAwait(false);
        try
        {
            return await this.StopGateActivePlayerAsync(gate, expectedLease: null, expectedInstance: playerInstance)
                .ConfigureAwait(false);
        }
        finally
        {
            gate.Mutex.Release();
            this.ReleaseGateReference(gate);
        }
    }

    /// <summary>
    /// Executes an account-level session handover operation inside the single-flight gate for <paramref name="loginName"/>.
    /// </summary>
    /// <typeparam name="TResult">The result type.</typeparam>
    /// <param name="loginName">The account login name.</param>
    /// <param name="operation">The serialized operation receiving the gate transition scope.</param>
    /// <returns>The operation result.</returns>
    internal async ValueTask<TResult> ExecuteAccountTransitionAsync<TResult>(
        string loginName,
        Func<IAccountTransitionScope, ValueTask<TResult>> operation)
    {
        var normalizedKey = OfflineSessionLease.NormalizeAccountKey(loginName);
        var gate = this.AcquireGateReference(normalizedKey);
        await gate.Mutex.WaitAsync().ConfigureAwait(false);
        try
        {
            var scope = new GateTransitionScope(this, gate);
            return await operation(scope).ConfigureAwait(false);
        }
        finally
        {
            gate.Mutex.Release();
            this.ReleaseGateReference(gate);
        }
    }

    private static async ValueTask TransitionToOfflineAsync(Player realPlayer, string loginName)
    {
        await realPlayer
            .InvokeViewPlugInAsync<ILogoutPlugIn>(p => p.LogoutAsync(LogoutType.CloseGame))
            .ConfigureAwait(false);
        await realPlayer.DisconnectAsync().ConfigureAwait(false);
        await LogOffFromLoginServerAsync(realPlayer, loginName).ConfigureAwait(false);
    }

    private static async ValueTask CleanupFailedSentinelAsync(OfflinePlayer sentinel)
    {
        try
        {
            await sentinel.GameContext.RemovePlayerAsync(sentinel).ConfigureAwait(false);
        }
        catch
        {
            // Ignore cleanup failure when sentinel never entered context.
        }

        await sentinel.DisposeAsync().ConfigureAwait(false);
    }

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

        if (!disconnectedRealPlayer
            && realPlayer.SelectedCharacter?.Inventory is not null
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
                "Failed to refund offline initial Zen cost ({Cost}) for account '{LoginName}', character '{CharacterName}'.",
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

        return (int)Math.Min(cost, int.MaxValue);
    }

    private static async ValueTask LogOffFromLoginServerAsync(Player player, string loginName)
    {
        if (player.GameContext is not IGameServerContext gsCtx)
        {
            return;
        }

        var canonicalName = player.Account?.LoginName ?? loginName;
        try
        {
            await gsCtx.LoginServer.LogOffAsync(canonicalName, gsCtx.Id).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogWarning(ex, "Could not log off from login server during offline player start.");
        }
    }

    private async ValueTask<bool> StartInsideGateAsync(
        AccountTransitionGate gate,
        Player realPlayer,
        string loginName,
        string characterName)
    {
        if (gate.ActiveLease is not null)
        {
            return false;
        }

        var initialCost = CalculateInitialZenCost(realPlayer);
        if (initialCost > 0 && !realPlayer.TryRemoveMoney(initialCost))
        {
            return false;
        }

        var clock = this._timeProvider ?? realPlayer.TimeProvider;
        var sentinel = new OfflinePlayer(realPlayer.GameContext, clock);
        var generation = Interlocked.Increment(ref this._nextGeneration);
        var lease = new OfflineSessionLease(gate.NormalizedKey, generation, sentinel);
        sentinel.SessionLease = lease;

        var disconnectedRealPlayer = false;
        try
        {
            await TransitionToOfflineAsync(realPlayer, loginName).ConfigureAwait(false);
            disconnectedRealPlayer = true;

            if (!await sentinel.InitializeAsync(loginName, characterName).ConfigureAwait(false))
            {
                await RefundInitialZenCostAsync(
                    realPlayer,
                    loginName,
                    characterName,
                    initialCost,
                    disconnectedRealPlayer).ConfigureAwait(false);
                await CleanupFailedSentinelAsync(sentinel).ConfigureAwait(false);
                return false;
            }

            lock (this._gateTableLock)
            {
                gate.ActiveLease = lease;
            }

            this._activePlayers[gate.NormalizedKey] = sentinel;
            return true;
        }
        catch
        {
            await RefundInitialZenCostAsync(
                realPlayer,
                loginName,
                characterName,
                initialCost,
                disconnectedRealPlayer).ConfigureAwait(false);
            await CleanupFailedSentinelAsync(sentinel).ConfigureAwait(false);
            throw;
        }
    }

    private async ValueTask<bool> StopGateActivePlayerAsync(
        AccountTransitionGate gate,
        OfflineSessionLease? expectedLease,
        OfflinePlayer? expectedInstance)
    {
        var activeLease = gate.ActiveLease;
        if (activeLease is null)
        {
            return false;
        }

        if (expectedLease is not null && !ReferenceEquals(activeLease, expectedLease))
        {
            return false;
        }

        if (expectedInstance is not null && !ReferenceEquals(activeLease.Player, expectedInstance))
        {
            return false;
        }

        var offlinePlayer = activeLease.Player;
        try
        {
            await offlinePlayer.StopAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            offlinePlayer.Logger.LogError(
                ex,
                "Error stopping offline player session for {0}.",
                offlinePlayer.AccountLoginName ?? gate.NormalizedKey);
        }
        finally
        {
            await offlinePlayer.GameContext.RemovePlayerAsync(offlinePlayer).ConfigureAwait(false);
            await offlinePlayer.DisposeAsync().ConfigureAwait(false);
            this._activePlayers.TryRemove(gate.NormalizedKey, out _);
            lock (this._gateTableLock)
            {
                if (ReferenceEquals(gate.ActiveLease, activeLease))
                {
                    gate.ActiveLease = null;
                }
            }
        }

        return true;
    }

    private AccountTransitionGate AcquireGateReference(string normalizedKey)
    {
        lock (this._gateTableLock)
        {
            if (!this._accountGates.TryGetValue(normalizedKey, out var gate))
            {
                gate = new AccountTransitionGate(normalizedKey);
                this._accountGates[normalizedKey] = gate;
            }

            gate.RefCount++;
            return gate;
        }
    }

    private void ReleaseGateReference(AccountTransitionGate gate)
    {
        var shouldDispose = false;
        lock (this._gateTableLock)
        {
            gate.RefCount--;
            if (gate.RefCount == 0 && gate.ActiveLease is null)
            {
                this._accountGates.Remove(gate.NormalizedKey);
                shouldDispose = true;
            }
        }

        if (shouldDispose)
        {
            gate.Mutex.Dispose();
        }
    }

    private sealed class AccountTransitionGate(string normalizedKey)
    {
        public string NormalizedKey { get; } = normalizedKey;

        public SemaphoreSlim Mutex { get; } = new(1, 1);

        public int RefCount { get; set; }

        public OfflineSessionLease? ActiveLease { get; set; }
    }

    private sealed class GateTransitionScope(OfflinePlayerManager manager, AccountTransitionGate gate)
        : IAccountTransitionScope
    {
        public string NormalizedAccountKey => gate.NormalizedKey;

        public OfflinePlayer? ActivePlayer => gate.ActiveLease?.Player;

        public ValueTask<bool> StopActiveAsync()
            => manager.StopGateActivePlayerAsync(gate, expectedLease: null, expectedInstance: null);
    }
}
