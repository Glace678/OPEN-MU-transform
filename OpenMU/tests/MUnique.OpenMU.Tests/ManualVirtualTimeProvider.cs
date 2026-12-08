// <copyright file="ManualVirtualTimeProvider.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;

/// <summary>
/// A thread-safe, deterministically stepped <see cref="TimeProvider"/> supporting both UTC wall clock,
/// high-resolution timestamps, <see cref="PeriodicTimer"/>, and <see cref="Task.Delay(TimeSpan, TimeProvider, CancellationToken)"/>.
/// </summary>
internal sealed class ManualVirtualTimeProvider : TimeProvider
{
    private readonly object _sync = new();
    private readonly List<ScheduledVirtualTimer> _timers = new();
    private DateTimeOffset _utcNow;

    /// <summary>
    /// Initializes a new instance of the <see cref="ManualVirtualTimeProvider"/> class.
    /// </summary>
    /// <param name="initialUtc">The initial UTC timestamp.</param>
    public ManualVirtualTimeProvider(DateTimeOffset? initialUtc = null)
    {
        this._utcNow = initialUtc ?? new DateTimeOffset(2026, 8, 1, 0, 0, 0, TimeSpan.Zero);
    }

    /// <inheritdoc />
    public override long TimestampFrequency => TimeSpan.TicksPerSecond;

    /// <inheritdoc />
    public override DateTimeOffset GetUtcNow()
    {
        lock (this._sync)
        {
            return this._utcNow;
        }
    }

    /// <inheritdoc />
    public override long GetTimestamp()
    {
        lock (this._sync)
        {
            return this._utcNow.UtcTicks;
        }
    }

    /// <inheritdoc />
    public override ITimer CreateTimer(TimerCallback callback, object? state, TimeSpan dueTime, TimeSpan period)
    {
        ArgumentNullException.ThrowIfNull(callback);
        var timer = new ScheduledVirtualTimer(this, callback, state);
        timer.Change(dueTime, period);
        lock (this._sync)
        {
            this._timers.Add(timer);
        }

        return timer;
    }

    /// <summary>
    /// Advances the virtual clock by <paramref name="delta"/> and fires all timers whose deadlines are reached.
    /// </summary>
    /// <param name="delta">The non-negative duration to advance.</param>
    public void Advance(TimeSpan delta)
    {
        ArgumentOutOfRangeException.ThrowIfLessThan(delta, TimeSpan.Zero);

        List<ScheduledVirtualTimer> dueTimers = new();
        lock (this._sync)
        {
            this._utcNow += delta;
            for (var i = this._timers.Count - 1; i >= 0; i--)
            {
                var timer = this._timers[i];
                if (timer.IsDisposed)
                {
                    this._timers.RemoveAt(i);
                    continue;
                }

                if (timer.TryMarkTriggeredLocked(this._utcNow))
                {
                    dueTimers.Add(timer);
                }
            }
        }

        foreach (var timer in dueTimers)
        {
            timer.InvokeCallback();
        }
    }

    /// <summary>
    /// Advances the virtual clock in discrete steps, allowing async thread-pool continuations to arm follow-up timers.
    /// </summary>
    /// <param name="totalDuration">The total duration to advance.</param>
    /// <param name="step">The step granularity.</param>
    public async ValueTask AdvanceSteppedAsync(TimeSpan totalDuration, TimeSpan step)
    {
        ArgumentOutOfRangeException.ThrowIfLessThan(totalDuration, TimeSpan.Zero);
        ArgumentOutOfRangeException.ThrowIfLessThanOrEqual(step, TimeSpan.Zero);

        var remaining = totalDuration;
        while (remaining > TimeSpan.Zero)
        {
            var slice = remaining < step ? remaining : step;
            this.Advance(slice);
            remaining -= slice;
            await Task.Yield();
            await Task.Delay(2).ConfigureAwait(false);
        }
    }

    private sealed class ScheduledVirtualTimer(
        ManualVirtualTimeProvider owner,
        TimerCallback callback,
        object? state) : ITimer
    {
        private DateTimeOffset _dueAtUtc = DateTimeOffset.MaxValue;
        private TimeSpan _period = Timeout.InfiniteTimeSpan;
        private bool _disposed;

        public bool IsDisposed
        {
            get
            {
                lock (owner._sync)
                {
                    return this._disposed;
                }
            }
        }

        public bool Change(TimeSpan dueTime, TimeSpan period)
        {
            lock (owner._sync)
            {
                if (this._disposed)
                {
                    return false;
                }

                this._period = period;
                if (dueTime == Timeout.InfiniteTimeSpan)
                {
                    this._dueAtUtc = DateTimeOffset.MaxValue;
                }
                else
                {
                    var clamped = dueTime < TimeSpan.Zero ? TimeSpan.Zero : dueTime;
                    this._dueAtUtc = owner._utcNow + clamped;
                }

                return true;
            }
        }

        public void Dispose()
        {
            lock (owner._sync)
            {
                this._disposed = true;
                this._dueAtUtc = DateTimeOffset.MaxValue;
            }
        }

        public ValueTask DisposeAsync()
        {
            this.Dispose();
            return ValueTask.CompletedTask;
        }

        public bool TryMarkTriggeredLocked(DateTimeOffset nowUtc)
        {
            if (this._disposed || this._dueAtUtc == DateTimeOffset.MaxValue || nowUtc < this._dueAtUtc)
            {
                return false;
            }

            if (this._period > TimeSpan.Zero)
            {
                this._dueAtUtc = nowUtc + this._period;
            }
            else
            {
                this._dueAtUtc = DateTimeOffset.MaxValue;
            }

            return true;
        }

        public void InvokeCallback()
        {
            callback(state);
        }
    }
}
