// <copyright file="DuelRoom.Lifecycle.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Drive duel countdown, terminal outcomes and cleanup.
// Entry points: Run, cancel, expire and dispose a duel room.
// Collaborators: The injected clock, duel state lock, player views and room allocator.
// Invariant: Exactly one contender runs terminal callbacks; state and admission are ordered before external calls.

namespace MUnique.OpenMU.GameLogic;

using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.GameLogic.Views.Duel;

/// <content>
/// Contains this class's focused domain operations.
/// </content>
public sealed partial class DuelRoom
{
    /// <summary>
    /// Starts the duel and observes its complete lifecycle.
    /// </summary>
    /// <returns>The task that completes after cleanup.</returns>
    public async Task RunDuelAsync()
    {
        if (Interlocked.Exchange(ref this._loopStarted, 1) != 0)
        {
            return;
        }

        try
        {
            if (await this.TryStartDuelAsync().ConfigureAwait(false))
            {
                await this.RunScoreLoopAsync().ConfigureAwait(false);
            }
        }
        catch (OperationCanceledException) when (this._shutdownToken.IsCancellationRequested)
        {
            this.TryCancelState();
        }
        catch (Exception ex)
        {
            this.Requester.Logger.LogWarning(ex, "Duel {DuelIndex} could not finish the normal lifecycle.", this.Index);
            this.TryCancelState();
        }

        await this.CompleteOnceAsync(null).ConfigureAwait(false);
    }

    /// <summary>
    /// Cancels and stops the duel without overriding an already committed match result.
    /// </summary>
    /// <returns>The cancellation operation.</returns>
    public async ValueTask CancelDuelAsync()
    {
        DuelState previous;
        using (await this.Lock.LockAsync().ConfigureAwait(false))
        {
            previous = this.State;
            if (!this.TryCancelState())
            {
                return;
            }
        }

        if (Volatile.Read(ref this._cts) is { } cts)
        {
            try
            {
                await cts.CancelAsync().ConfigureAwait(false);
            }
            catch (ObjectDisposedException)
            {
                // A winning cleanup contender has already released this token source.
            }
        }

        if (previous is DuelState.DuelRequested or DuelState.Undefined)
        {
            await this.CompleteOnceAsync(null).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Completes a failed admission without resetting an already finished duel.
    /// </summary>
    /// <param name="startResult">The reason the duel did not start.</param>
    /// <returns>The cleanup operation.</returns>
    public async ValueTask ResetAndDisposeAsync(DuelStartResult startResult)
    {
        using (await this.Lock.LockAsync().ConfigureAwait(false))
        {
            if (this.State == DuelState.DuelFinished)
            {
                return;
            }

            this.State = startResult == DuelStartResult.Refused ? DuelState.DuelRefused : DuelState.DuelStartFailed;
        }

        await this.CompleteOnceAsync(startResult).ConfigureAwait(false);
    }

    /// <summary>Expires a pending request without racing a valid admission.</summary>
    /// <param name="utcNow">The time sampled from the manager clock.</param>
    /// <returns>Whether the requested room expired.</returns>
    internal async ValueTask<bool> TryExpireRequestAsync(DateTime utcNow)
    {
        using (await this.Lock.LockAsync().ConfigureAwait(false))
        {
            if (this.State != DuelState.DuelRequested || utcNow - this.CreatedAt <= DuelRoomManager.RequestTimeout)
            {
                return false;
            }

            this.State = DuelState.DuelRefused;
        }

        await this.CompleteOnceAsync(DuelStartResult.Refused).ConfigureAwait(false);
        return true;
    }

    /// <inheritdoc/>
    protected override async ValueTask DisposeAsyncCore()
    {
        if (Interlocked.Exchange(ref this._cts, null) is not { } cts)
        {
            return;
        }

        Player[] players;
        lock (this._stateSync)
        {
            if (!IsTerminal(this.State))
            {
                this.SetState(DuelState.DuelCancelled);
            }

            players = this.AllPlayers.ToArray();
            Volatile.Write(ref this._spectators, []);
        }

        try
        {
            await cts.CancelAsync().ConfigureAwait(false);
            if (this._enteredArena)
            {
                await this.MovePlayersToExitAsync(players).ConfigureAwait(false);
            }
        }
        finally
        {
            foreach (var player in players)
            {
                if (ReferenceEquals(player.DuelRoom, this))
                {
                    player.DuelRoom = null;
                }
            }

            cts.Dispose();
            await this.Requester.GameContext.DuelRoomManager.GiveBackDuelRoomAsync(this).ConfigureAwait(false);
            await base.DisposeAsyncCore().ConfigureAwait(false);
        }
    }

    private async ValueTask<bool> TryStartDuelAsync()
    {
        while (this.Requester.Id == default || this.Opponent.Id == default)
        {
            await this.DelayAsync(500, this._shutdownToken).ConfigureAwait(false);
        }

        if (this.Requester.CurrentMap?.Definition != this.Area.FirstPlayerGate?.Map
            || this.Opponent.CurrentMap?.Definition != this.Area.SecondPlayerGate?.Map)
        {
            throw new InvalidOperationException("Duel cannot start after a participant leaves the map.");
        }

        lock (this._stateSync)
        {
            if (IsTerminal(this.State))
            {
                return false;
            }

            this.SetState(DuelState.DuelAccepted);
        }

        await this.SendCountdownAsync().ConfigureAwait(false);
        this._shutdownToken.ThrowIfCancellationRequested();
        await this.NotifyDuelStartedAsync().ConfigureAwait(false);
        lock (this._stateSync)
        {
            if (this.State != DuelState.DuelAccepted)
            {
                return false;
            }

            this.SetState(DuelState.DuelStarted);
            return true;
        }
    }

    private async ValueTask SendCountdownAsync()
    {
        for (var remaining = 5; remaining > 0; remaining--)
        {
            this._shutdownToken.ThrowIfCancellationRequested();
            var seconds = remaining;
            await this.AllPlayers.ForEachAsync(p => p.ShowLocalizedGoldenMessageAsync(
                nameof(PlayerMessage.DuelBattleBeginsInSecondsFormat), seconds)).ConfigureAwait(false);
            await this.DelayAsync(1000, this._shutdownToken).ConfigureAwait(false);
        }
    }

    private async ValueTask NotifyDuelStartedAsync()
    {
        await this.NotifyRequestResultAsync(this.Requester, this.Opponent, DuelStartResult.Success)
            .ConfigureAwait(false);
        await this.NotifyRequestResultAsync(this.Opponent, this.Requester, DuelStartResult.Success)
            .ConfigureAwait(false);

        foreach (var participant in new[] { this.Requester, this.Opponent })
        {
            await participant.InvokeViewPlugInAsync<IShowDuelScoreUpdatePlugIn>(p => p.UpdateScoreAsync(this))
                .ConfigureAwait(false);
            await participant.InvokeViewPlugInAsync<IInitializeDuelPlugIn>(p => p.InitializeDuelAsync(this))
                .ConfigureAwait(false);
        }
    }

    private async ValueTask RunScoreLoopAsync()
    {
        while (!IsTerminal(this.State))
        {
            await this.DelayAsync(1000, this._shutdownToken).ConfigureAwait(false);
            if (!IsTerminal(this.State))
            {
                await this.SendCurrentStateToAllPlayersAsync().ConfigureAwait(false);
            }
        }
    }

    private bool TryCancelState()
    {
        lock (this._stateSync)
        {
            if (IsTerminal(this.State))
            {
                return false;
            }

            this.SetState(DuelState.DuelCancelled);
            return true;
        }
    }

    private async ValueTask CompleteOnceAsync(DuelStartResult? startResult)
    {
        if (Interlocked.Exchange(ref this._completionStarted, 1) != 0)
        {
            return;
        }

        try
        {
            await this.NotifyTerminalStateAsync(startResult).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.Requester.Logger.LogWarning(ex, "Could not notify terminal outcome of duel {Index}.", this.Index);
        }
        finally
        {
            await this.DisposeAsync().ConfigureAwait(false);
        }
    }

    private async ValueTask NotifyTerminalStateAsync(DuelStartResult? startResult)
    {
        if (startResult == DuelStartResult.Refused)
        {
            await this.NotifyRequestResultAsync(this.Requester, this.Opponent, DuelStartResult.Refused)
                .ConfigureAwait(false);
            return;
        }

        await this.Opponent.ResetPetBehaviorAsync().ConfigureAwait(false);
        await this.Requester.ResetPetBehaviorAsync().ConfigureAwait(false);
        if (this.State == DuelState.DuelFinished)
        {
            await this.NotifyDuelFinishedAsync().ConfigureAwait(false);
            await this.DelayAsync(10000, this._shutdownToken).ConfigureAwait(false);
            return;
        }

        await this.AllPlayers.ForEachAsync(player => player.InvokeViewPlugInAsync<IDuelEndedPlugIn>(
            plugin => plugin.DuelEndedAsync())).ConfigureAwait(false);
        if (startResult is { } failed && failed != DuelStartResult.Undefined)
        {
            await this.NotifyRequestResultAsync(this.Requester, this.Opponent, failed).ConfigureAwait(false);
            await this.NotifyRequestResultAsync(this.Opponent, this.Requester, failed).ConfigureAwait(false);
        }
    }

    private ValueTask NotifyRequestResultAsync(Player player, Player other, DuelStartResult result)
        => player.InvokeViewPlugInAsync<IShowDuelRequestResultPlugIn>(
            plugin => plugin.ShowDuelRequestResultAsync(result, other));

    private Task DelayAsync(int milliseconds, CancellationToken cancellationToken)
        => Task.Delay(TimeSpan.FromMilliseconds(milliseconds), this._timeProvider, cancellationToken);

    private async ValueTask NotifyDuelFinishedAsync()
    {
        var winner = this.ScoreRequester > this.ScoreOpponent ? this.Requester : this.Opponent;
        var loser = this.Requester == winner ? this.Opponent : this.Requester;
        await this.AllPlayers.ForEachAsync(player => player.InvokeViewPlugInAsync<IDuelFinishedPlugIn>(
            p => p.DuelFinishedAsync(winner, loser))).ConfigureAwait(false);
    }

    private async ValueTask SendCurrentStateToAllPlayersAsync()
    {
        await this.AllPlayers.ForEachAsync(p => p.InvokeViewPlugInAsync<IShowDuelScoreUpdatePlugIn>(
            p => p.UpdateScoreAsync(this))).ConfigureAwait(false);

        foreach (var spectator in Volatile.Read(ref this._spectators).Reverse())
        {
            await spectator.InvokeViewPlugInAsync<IDuelHealthUpdatePlugIn>(p => p.UpdateHealthAsync(this))
                .ConfigureAwait(false);
        }
    }
}
