// <copyright file="OfflinePlayerMuHelper.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Offline;

using System.Threading;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.PlayerActions;

/// <summary>
/// Server-side intelligence that drives an <see cref="OfflinePlayer"/> after the real client disconnects.
/// </summary>
public sealed class OfflinePlayerMuHelper : AsyncDisposable
{
    private static readonly TimeSpan TickInterval = TimeSpan.FromMilliseconds(500);

    private readonly OfflinePlayer _player;
    private readonly TimeProvider _timeProvider;
    private readonly CombatHandler _combatHandler;
    private readonly BuffHandler _buffHandler;
    private readonly ItemPickupHandler _itemPickupHandler;
    private readonly MovementHandler _movementHandler;
    private readonly RepairHandler _repairHandler;
    private readonly ZenConsumptionHandler _zenHandler;
    private readonly HealingHandler _healingHandler;
    private readonly PetHandler _petHandler;
    private readonly CancellationTokenSource _cts = new();
    private readonly EventHandler<DeathInformation> _deathHandler;
    private readonly PeriodicTimer _timer;

    private Task? _loopTask;
    private Task? _petInitTask;
    private bool _isDead;

    /// <summary>
    /// Initializes a new instance of the <see cref="OfflinePlayerMuHelper"/> class.
    /// </summary>
    /// <param name="player">The offline player.</param>
    public OfflinePlayerMuHelper(OfflinePlayer player)
        : this(player, null)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="OfflinePlayerMuHelper"/> class.
    /// </summary>
    /// <param name="player">The offline player.</param>
    /// <param name="timeProvider">The optional time provider for phase jitter and periodic ticks.</param>
    public OfflinePlayerMuHelper(OfflinePlayer player, TimeProvider? timeProvider)
        : this(player, timeProvider, null)
    {
    }

    internal OfflinePlayerMuHelper(
        OfflinePlayer player,
        TimeProvider? timeProvider,
        IPetCommandManager? petCommandManager)
    {
        this._player = player;
        this._timeProvider = timeProvider ?? player.TimeProvider;
        this._timer = new PeriodicTimer(TickInterval, this._timeProvider);

        var config = player.MuHelperSettings;
        this._buffHandler = new BuffHandler(player, config);
        this._healingHandler = new HealingHandler(player, config);
        this._itemPickupHandler = new ItemPickupHandler(player, config);
        this._movementHandler = new MovementHandler(player, config);
        this._combatHandler = new CombatHandler(player, config, this._movementHandler);
        this._repairHandler = new RepairHandler(player, config);
        this._zenHandler = new ZenConsumptionHandler(player, this._timeProvider);
        this._petHandler = new PetHandler(player, config, petCommandManager);

        this.LogInitialConfiguration(config);
        this._deathHandler = (_, e) => this.OnPlayerDied(e);
        this._player.Died += this._deathHandler;
    }

    /// <summary>Starts the AI loop and a separate pet AI.</summary>
    public void Start()
    {
        if (this.IsDisposed || this.IsDisposing || this._cts.IsCancellationRequested)
        {
            return;
        }

        this._petInitTask = this.InitializePetAsync(this._cts.Token);
        this._loopTask = this.RunLoopAsync(this._cts.Token);
    }

    /// <inheritdoc />
    protected override async ValueTask DisposeAsyncCore()
    {
        this._timer.Dispose();
        try
        {
            await this._cts.CancelAsync().ConfigureAwait(false);
        }
        catch (ObjectDisposedException)
        {
            // Already cancelled and disposed synchronously.
        }

        await this.AwaitLoopShutdownAsync().ConfigureAwait(false);
        await this.AwaitPetInitShutdownAsync().ConfigureAwait(false);

        await this._petHandler.StopAsync().ConfigureAwait(false);
        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    /// <inheritdoc />
    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            this._player.Died -= this._deathHandler;
            this._timer.Dispose();
            try
            {
                this._cts.Cancel();
            }
            catch (ObjectDisposedException)
            {
                // Ignore if already disposed.
            }

            this._cts.Dispose();
        }

        base.Dispose(disposing);
    }

    private void LogInitialConfiguration(IMuHelperSettings? config)
    {
        if (config is null)
        {
            this._player.Logger.LogDebug(
                "Offline player started for {CharacterName} without a valid MU Helper configuration.",
                this._player.Name);
            return;
        }

        this._player.Logger.LogDebug(
            "Offline player configuration for {CharacterName}: MuHelperSettings={Settings}.",
            this._player.Name,
            config);
    }

    private async ValueTask AwaitLoopShutdownAsync()
    {
        if (this._loopTask is not { } loopTask)
        {
            return;
        }

        try
        {
            await loopTask.ConfigureAwait(false);
        }
        catch (Exception ex) when (ex is OperationCanceledException or ObjectDisposedException)
        {
            // Expected during shutdown.
        }
        catch (Exception ex)
        {
            this._player.Logger.LogError(
                ex,
                "Error in offline player helper loop task for {AccountLoginName}.",
                this._player.AccountLoginName);
        }
    }

    private async Task InitializePetAsync(CancellationToken cancellationToken)
    {
        if (cancellationToken.IsCancellationRequested)
        {
            return;
        }

        await this._petHandler.InitializeAsync().ConfigureAwait(false);
    }

    private async ValueTask AwaitPetInitShutdownAsync()
    {
        if (this._petInitTask is not { } petInitTask)
        {
            return;
        }

        try
        {
            await petInitTask.ConfigureAwait(false);
        }
        catch (Exception ex) when (ex is OperationCanceledException or ObjectDisposedException)
        {
            // Expected during shutdown.
        }
        catch (Exception ex)
        {
            this._player.Logger.LogError(
                ex,
                "Error awaiting pet initialization for {AccountLoginName}.",
                this._player.AccountLoginName);
        }
    }

    private void OnPlayerDied(DeathInformation e)
    {
        this._player.Logger.LogDebug(
            "Offline player '{Name}' died. Killer: {KillerName}.",
            this._player.Name,
            e.KillerName);
        this._isDead = true;
    }

    private async Task RunLoopAsync(CancellationToken cancellationToken)
    {
        var jitterDelay = TimeSpan.FromMilliseconds(Rand.NextInt(0, 500));
        if (jitterDelay > TimeSpan.Zero)
        {
            await Task.Delay(jitterDelay, this._timeProvider, cancellationToken).ConfigureAwait(false);
        }

        while (await this._timer.WaitForNextTickAsync(cancellationToken).ConfigureAwait(false))
        {
            cancellationToken.ThrowIfCancellationRequested();
            await this.SafeTickAsync(cancellationToken).ConfigureAwait(false);
        }
    }

    private async Task SafeTickAsync(CancellationToken cancellationToken)
    {
        try
        {
            await this._player
                .RunPersistenceExclusiveAsync(() => this.TickAsync(cancellationToken))
                .ConfigureAwait(false);
            this._player.OnAiTickSucceeded();
        }
        catch (OperationCanceledException)
        {
            // Expected during shutdown.
        }
        catch (Exception ex)
        {
            this._player.Logger.LogError(
                ex,
                "Error in offline player helper tick for {AccountLoginName}.",
                this._player.AccountLoginName);
            this._player.OnAiTickFailed();
        }
    }

    private async ValueTask TickAsync(CancellationToken cancellationToken)
    {
        await this._player.DrainPendingBotActionsAsync().ConfigureAwait(false);

        if (await this.HandleDeathAsync().ConfigureAwait(false))
        {
            return;
        }

        if (cancellationToken.IsCancellationRequested
            || this._player.PlayerState.CurrentState != PlayerState.EnteredWorld)
        {
            return;
        }

        if (!await this._zenHandler.DeductZenAsync().ConfigureAwait(false))
        {
            await this.ScheduleInstanceSelfStopAsync().ConfigureAwait(false);
            return;
        }

        await this._repairHandler.PerformRepairsAsync().ConfigureAwait(false);
        await this._petHandler.CheckPetDurabilityAsync().ConfigureAwait(false);

        if (this.IsOnSkillCooldown())
        {
            return;
        }

        if (!await this._buffHandler.PerformBuffsAsync().ConfigureAwait(false))
        {
            return;
        }

        await this._healingHandler.PerformHealthRecoveryAsync().ConfigureAwait(false);
        await this._combatHandler.PerformDrainLifeRecoveryAsync().ConfigureAwait(false);
        await this._itemPickupHandler.PickupItemsAsync().ConfigureAwait(false);

        if (this._player.IsWalking)
        {
            return;
        }

        if (!await this._movementHandler.RegroupAsync().ConfigureAwait(false))
        {
            return;
        }

        await this._combatHandler.PerformAttackAsync().ConfigureAwait(false);
    }

    private async ValueTask<bool> HandleDeathAsync()
    {
        if (!this._isDead)
        {
            return false;
        }

        if (!this._player.IsAlive)
        {
            return true;
        }

        if (this._player.RespawnAndContinue)
        {
            this._isDead = false;
            this._player.HuntingOrigin = this._player.Position;
            this._player.ArmRevengeAfterRespawn();
            this._player.Logger.LogInformation("Bot '{Name}' respawned; resuming.", this._player.Name);
            return false;
        }

        this._player.Logger.LogInformation(
            "Offline player died and successfully respawned. Stopping session for {0}.",
            this._player.AccountLoginName);
        await this.ScheduleInstanceSelfStopAsync().ConfigureAwait(false);
        return true;
    }

    private async ValueTask ScheduleInstanceSelfStopAsync()
    {
        if (this._player.Account?.LoginName is null && this._player.SessionLease is null)
        {
            return;
        }

        await this._cts.CancelAsync().ConfigureAwait(false);
        var playerInstance = this._player;
        var lease = playerInstance.SessionLease;
        DeferredAction.Start(async () =>
        {
            try
            {
                if (lease is not null)
                {
                    await playerInstance.GameContext.OfflinePlayerManager.StopAsync(lease).ConfigureAwait(false);
                }
                else
                {
                    await playerInstance.GameContext.OfflinePlayerManager
                        .StopInstanceAsync(playerInstance)
                        .ConfigureAwait(false);
                }
            }
            catch (Exception ex)
            {
                playerInstance.Logger.LogError(
                    ex,
                    "Error stopping offline player session for {0}.",
                    playerInstance.AccountLoginName);
            }
        });
    }

    private bool IsOnSkillCooldown()
    {
        if (this._combatHandler.SkillCooldownTicks > 0)
        {
            this._combatHandler.DecrementCooldown();
            return true;
        }

        return false;
    }
}
