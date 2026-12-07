// <copyright file="MiniGameContext.Clock.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Both timer and deterministic driver pass through the same serialized production transitions.

namespace MUnique.OpenMU.GameLogic.MiniGames;

using System.Threading;

public partial class MiniGameContext
{
    private readonly HashSet<byte> _startedWaves = [];

    /// <summary>Advances the real event engine to the clock's current time, in FIFO order with map events.</summary>
    internal ValueTask TickAsync() => this._events.InvokeAsync(this.AdvanceMatchAsync);

    /// <summary>Enqueues an action which may need to respond asynchronously to a player.</summary>
    protected ValueTask RunOnEventLoopAsync(Func<ValueTask> operation) => this._events.InvokeAsync(operation);

    /// <summary>Processes a match signal only before the unique settlement boundary.</summary>
    protected void PostMatchEvent(Func<ValueTask> operation) =>
        this._events.Post(() => this.IsEventRunning && !this._finishRequested
            ? operation()
            : ValueTask.CompletedTask);

    /// <summary>Updates the concrete game's once-per-tick status.</summary>
    protected virtual ValueTask UpdateMatchAsync(TimeSpan elapsed, TimeSpan remaining) => ValueTask.CompletedTask;

    private async Task DisposeWhenFinishedAsync()
    {
        try
        {
            await this._events.Drained.ConfigureAwait(false);
            await this.DisposeAsync().ConfigureAwait(false);
            await this._cleanupFinished.Task.ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Mini game cleanup failed.");
        }
    }

    private void QueueTick()
    {
        if (Interlocked.Exchange(ref this._tickPending, 1) == 0)
        {
            this._events.Post(this.RunTickAsync);
        }
    }

    private async ValueTask RunTickAsync()
    {
        Interlocked.Exchange(ref this._tickPending, 0);
        await this.AdvanceMatchAsync().ConfigureAwait(false);
    }

    private async ValueTask AdvanceMatchAsync()
    {
        if (this.IsDisposing || this.IsDisposed)
        {
            return;
        }

        var now = this.Clock.GetUtcNow();
        if (this.State == MiniGameState.Open)
        {
            await this.AdvanceEntranceAsync(now).ConfigureAwait(false);
        }

        if (this.State == MiniGameState.Closed && now >= this._schedule.Starts)
        {
            await this.StartAsync().ConfigureAwait(false);
        }

        if (this.State == MiniGameState.Playing)
        {
            await this.AdvancePlayingAsync(now).ConfigureAwait(false);
        }

        if (this.State == MiniGameState.Ended)
        {
            await this.AdvanceExitAsync(now).ConfigureAwait(false);
        }
    }

    private async ValueTask AdvanceEntranceAsync(DateTimeOffset now)
    {
        if (now < this._schedule.EntranceCloses)
        {
            await this.AnnounceEntranceAsync(now).ConfigureAwait(false);
            return;
        }

        await this.CloseEntranceAsync().ConfigureAwait(false);
        if (this.PlayerCount >= this.MinimumPlayerCount)
        {
            await this.ShowCountdownMessageAsync().ConfigureAwait(false);
            return;
        }

        await this.ShowGoldenMessageAsync(nameof(PlayerMessage.MiniGameCantStartWithLessThanPlayers),
            this.MinimumPlayerCount).ConfigureAwait(false);
        if (this.Definition.EntranceFee > 0)
        {
            await this.ForEachPlayerAsync(player =>
            {
                player.TryAddMoney(this.Definition.EntranceFee);
                return Task.CompletedTask;
            }).ConfigureAwait(false);
        }

        this.State = MiniGameState.Ended;
        this._events.Complete();
    }

    private async ValueTask AnnounceEntranceAsync(DateTimeOffset now)
    {
        if (this.Definition.MapCreationPolicy == MiniGameMapCreationPolicy.Shared
            || now < this._schedule.NextEntranceNotice)
        {
            return;
        }

        var minutes = (int)(this._schedule.EntranceCloses - this._schedule.NextEntranceNotice).TotalMinutes;
        this._schedule.NextEntranceNotice = now + TimeSpan.FromMinutes(1);
        if (minutes > 0)
        {
            await this.ShowGoldenMessageAsync(nameof(PlayerMessage.MiniGameStartsInMinutesFormat),
                this.Definition.Name, minutes).ConfigureAwait(false);
        }
    }

    private async ValueTask AdvancePlayingAsync(DateTimeOffset now)
    {
        var elapsed = now - this._schedule.Starts;
        var remaining = (this._schedule.Ends - now).AtLeast(TimeSpan.Zero);
        if (!this._finishRequested && now > this._schedule.LastUpdate)
        {
            this._schedule.LastUpdate = now;
            await this.UpdateWavesAsync(elapsed).ConfigureAwait(false);
            await this.UpdateMatchAsync(elapsed, remaining).ConfigureAwait(false);
        }

        if (remaining > TimeSpan.Zero && !this._finishRequested)
        {
            return;
        }

        this._schedule.StartExit(now < this._schedule.Ends ? now : this._schedule.Ends);
        await this.StopAsync().ConfigureAwait(false);
    }

    private async ValueTask UpdateWavesAsync(TimeSpan elapsed)
    {
        foreach (var wave in this.Definition.SpawnWaves.OrderBy(w => w.StartTime).ThenBy(w => w.WaveNumber))
        {
            if (wave.StartTime > elapsed)
            {
                break;
            }

            if (this._startedWaves.Add(wave.WaveNumber))
            {
                await this.StartWaveAsync(wave).ConfigureAwait(false);
            }

            if (elapsed >= wave.EndTime)
            {
                this._currentSpawnWaves.TryRemove(wave.WaveNumber, out _);
            }
        }
    }

    private async ValueTask StartWaveAsync(MiniGameSpawnWave wave)
    {
        if (wave.Message is { } message)
        {
            await this.ShowGoldenMessageAsync(message).ConfigureAwait(false);
        }

        this._currentSpawnWaves[wave.WaveNumber] = wave;
        await this._mapInitializer.InitializeNpcsOnWaveStartAsync(this.Map, this, wave.WaveNumber)
            .ConfigureAwait(false);
    }

    private async ValueTask AdvanceExitAsync(DateTimeOffset now)
    {
        if (!this._schedule.ExitNoticeSent && now >= this._schedule.ExitNotice)
        {
            this._schedule.ExitNoticeSent = true;
            await this.ShowCountdownMessageAsync().ConfigureAwait(false);
        }

        if (now >= this._schedule.ExitCloses)
        {
            this._events.Complete();
        }
    }
}
