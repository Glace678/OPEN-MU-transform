// <copyright file="MuHelper.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.MuHelper;

using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;
using MUnique.OpenMU.GameLogic.Views.MuHelper;
using Nito.AsyncEx;

/// <summary>
/// Implements the logic of the 'MU Helper'.
/// </summary>
public class MuHelper : AsyncDisposable
{
    /// <summary>
    /// The <see cref="IElement"/> which is added to the players <see cref="IAttributeSystem"/>
    /// when the MU Helper is active.
    /// </summary>
    private static readonly IElement ActiveElement = new ConstantElement(1);

    /// <summary>
    /// Associated player.
    /// </summary>
    private readonly Player _player;

    /// <summary>
    /// The current configuration.
    /// </summary>
    private readonly MuHelperConfiguration _configuration;

    private readonly AsyncLock _lifecycleLock = new();

    private CancellationTokenSource? _stopCts;
    private Task? _runTask;
    private DateTime _startTimestamp;

    /// <summary>
    /// Initializes a new instance of the <see cref="MuHelper"/> class.
    /// </summary>
    /// <param name="player">current player.</param>
    public MuHelper(Player player)
    {
        this._player = player;
        this._configuration = this._player.GameContext.FeaturePlugIns.GetPlugIn<MuHelperFeaturePlugIn>()?.Configuration
            ?? new MuHelperConfiguration();
    }

    /// <summary>
    /// Start Mu Helper.
    /// </summary>
    public async ValueTask<bool> TryStartAsync()
    {
        using var l = await this._lifecycleLock.LockAsync().ConfigureAwait(false);
        if (this.IsDisposed || this.IsDisposing)
        {
            return false;
        }

        if (this._runTask is not null)
        {
            await this._player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.MuHelperAlreadyRunning))
                .ConfigureAwait(false);
            return false;
        }

        if (this._player.Level < this._configuration.MinLevel)
        {
            await this._player.ShowLocalizedBlueMessageAsync(
                nameof(PlayerMessage.MuHelperMinimumLevel),
                this._configuration.MinLevel).ConfigureAwait(false);
            return false;
        }

        if (this._player.Level > this._configuration.MaxLevel)
        {
            await this._player.ShowLocalizedBlueMessageAsync(
                nameof(PlayerMessage.MuHelperMaximumLevel),
                this._configuration.MaxLevel).ConfigureAwait(false);
            return false;
        }

        this._startTimestamp = this._player.TimeProvider.GetUtcNow().UtcDateTime;
        var requiredMoney = this.CalculateRequiredMoney();

        if (requiredMoney > 0 && !this._player.TryRemoveMoney(requiredMoney))
        {
            await this._player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.MuHelperRequiresMoney), requiredMoney)
                .ConfigureAwait(false);
            return false;
        }

        try
        {
            await this._player.InvokeViewPlugInAsync<IMuHelperStatusUpdatePlugIn>(p => p.StartAsync())
                .ConfigureAwait(false);
            if (requiredMoney > 0)
            {
                await this._player.InvokeViewPlugInAsync<IMuHelperStatusUpdatePlugIn>(p => p.ConsumeMoneyAsync(
                        (uint)requiredMoney))
                    .ConfigureAwait(false);
            }

            this._player.Attributes?.AddElement(ActiveElement, Stats.IsMuHelperActive);
            var stopCts = new CancellationTokenSource();
            this._stopCts = stopCts;

            // Even a synchronously failed loop must wait for this lock before clearing its published task.
            this._runTask = this.RunLoopAsync(stopCts);
            return true;
        }
        catch
        {
            if (requiredMoney > 0)
            {
                this._player.TryAddMoney(requiredMoney);
            }

            throw;
        }
    }

    /// <summary>
    /// Stops the MU Helper.
    /// </summary>
    public async ValueTask StopAsync()
    {
        try
        {
            Task runTask;
            using (await this._lifecycleLock.LockAsync().ConfigureAwait(false))
            {
                if (this._runTask is not { } currentRun || this._stopCts is not { } stopCts)
                {
                    return;
                }

                runTask = currentRun;

                // Request cancellation while the loop cannot dispose this source. Join after releasing the lock.
                await stopCts.CancelAsync().ConfigureAwait(false);
            }

            await runTask.ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._player.Logger.LogWarning(
                ex,
                "Exception during stopping the mu helper for {CharacterName}.",
                this._player.Name);
        }
    }

    /// <inheritdoc />
    protected override async ValueTask DisposeAsyncCore()
    {
        await this.StopAsync().ConfigureAwait(false);
    }

    private int CalculateRequiredMoney() =>
        MuHelperZenCostCalculator.Calculate(this._player, this._configuration, this._startTimestamp);

    private async Task RunLoopAsync(CancellationTokenSource stopCts)
    {
        var cancellationToken = stopCts.Token;
        try
        {
            var payInterval = this._configuration.PayInterval;
            if (payInterval <= TimeSpan.Zero)
            {
                this._player.Logger.LogDebug(
                    "MU Helper PayInterval is {PayInterval}. Stopping for {CharacterName}.",
                    payInterval,
                    this._player.Name);
                return;
            }

            using var timer = new PeriodicTimer(payInterval, this._player.TimeProvider);
            while (await timer.WaitForNextTickAsync(cancellationToken).ConfigureAwait(false))
            {
                cancellationToken.ThrowIfCancellationRequested();
                if (!await this.CollectAsync().ConfigureAwait(false))
                {
                    break;
                }
            }
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
            // Expected when StopAsync cancels this run.
        }
        catch (Exception ex)
        {
            this._player.Logger.LogWarning(
                ex,
                "MU Helper stopped unexpectedly for {CharacterName}.",
                this._player.Name);
        }
        finally
        {
            await this.CleanupFromLoopStopAsync(stopCts).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Performs the money collection.
    /// </summary>
    private async ValueTask<bool> CollectAsync()
    {
        var amount = this.CalculateRequiredMoney();
        if (amount <= 0)
        {
            return true;
        }

        if (this._player.TryRemoveMoney(amount))
        {
            await this._player.InvokeViewPlugInAsync<IMuHelperStatusUpdatePlugIn>(p => p.ConsumeMoneyAsync(
                (uint)amount)).ConfigureAwait(false);
            return true;
        }

        return false;
    }

    private async ValueTask CleanupFromLoopStopAsync(CancellationTokenSource stopCts)
    {
        using var l = await this._lifecycleLock.LockAsync().ConfigureAwait(false);
        if (!ReferenceEquals(this._stopCts, stopCts))
        {
            return;
        }

        this._runTask = null;
        this._stopCts = null;
        stopCts.Dispose();
        try
        {
            this._player.Attributes?.RemoveElement(ActiveElement, Stats.IsMuHelperActive);

            // Finish the stop notification before any new run can send its start notification.
            await this._player.InvokeViewPlugInAsync<IMuHelperStatusUpdatePlugIn>(p => p.StopAsync())
                .ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._player.Logger.LogWarning(
                ex,
                "Exception during stopping the mu helper for {CharacterName}.",
                this._player.Name);
        }
    }
}
