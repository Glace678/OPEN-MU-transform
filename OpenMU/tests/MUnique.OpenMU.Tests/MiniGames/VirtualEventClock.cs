// <copyright file="VirtualEventClock.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.Tests.MiniGames;

using System.Threading;

/// <summary>A manually advanced UTC clock. Missed periods coalesce like the production match clock.</summary>
internal sealed class VirtualEventClock : TimeProvider
{
    private readonly List<Deadline> _timers = new();
    private DateTimeOffset _now = new(2026, 8, 2, 0, 0, 0, TimeSpan.Zero);

    internal int ActiveTimers => this._timers.Count(t => t.IsScheduled);

    public override DateTimeOffset GetUtcNow() => this._now;

    public override long GetTimestamp() => this._now.UtcTicks;

    public override long TimestampFrequency => TimeSpan.TicksPerSecond;

    public override ITimer CreateTimer(TimerCallback callback, object? state, TimeSpan dueTime, TimeSpan period)
    {
        var timer = new Deadline(this, callback, state);
        timer.Change(dueTime, period);
        this._timers.Add(timer);
        return timer;
    }

    internal void Advance(TimeSpan elapsed, bool fire = true)
    {
        ArgumentOutOfRangeException.ThrowIfLessThan(elapsed, TimeSpan.Zero);
        this._now += elapsed;
        if (!fire)
        {
            return;
        }

        foreach (var timer in this._timers.ToArray())
        {
            timer.FireDue();
        }
    }

    private sealed class Deadline(VirtualEventClock clock, TimerCallback callback, object? state) : ITimer
    {
        private DateTimeOffset _due;
        private TimeSpan _period;
        private bool _disposed;

        internal bool IsScheduled => !this._disposed && this._due != DateTimeOffset.MaxValue;

        public bool Change(TimeSpan dueTime, TimeSpan period)
        {
            if (this._disposed)
            {
                return false;
            }

            this._period = period;
            this._due = dueTime == Timeout.InfiniteTimeSpan ? DateTimeOffset.MaxValue : clock._now + dueTime;
            return true;
        }

        public void Dispose() => this._disposed = true;

        public ValueTask DisposeAsync()
        {
            this.Dispose();
            return ValueTask.CompletedTask;
        }

        internal void FireDue()
        {
            if (!this.IsScheduled || clock._now < this._due)
            {
                return;
            }

            this._due = this._period > TimeSpan.Zero ? clock._now + this._period : DateTimeOffset.MaxValue;
            callback(state);
        }
    }
}
