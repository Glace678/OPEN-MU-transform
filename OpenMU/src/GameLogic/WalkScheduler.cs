// <copyright file="WalkScheduler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 职责：用分片最小堆调度器驱动全服 Walker 的变长步进截止时间，避免每步分配计时器与任务。
// 入口：WalkScheduler.Shared / CreateEntry / Schedule / Unschedule。
// 协作者：Walker 持有可复用的 Entry；回调执行时绝不持有分片锁。
// 不变量：仅非空分片持有 Timer；单次 Drain 有批量上限；Entry 仅属于一个固定分片。
namespace MUnique.OpenMU.GameLogic;

using System.Diagnostics;
using System.Threading;

/// <summary>
/// Sharded monotonic deadline scheduler for <see cref="Walker"/> steps.
/// Only nonempty shards own an active <see cref="Timer"/>.
/// </summary>
internal sealed class WalkScheduler
{
    private const int MinShardCount = 4;
    private const int MaxShardCount = 16;
    private const int MaxDrainBatchSize = 64;
    private const long MaxTimerDueMs = int.MaxValue - 100;

    private readonly Shard[] _shards;
    private int _nextShardIndex = -1;

    /// <summary>
    /// Initializes a new instance of the <see cref="WalkScheduler"/> class.
    /// </summary>
    /// <param name="shardCount">The number of shards, or 0 to use the processor-based default.</param>
    internal WalkScheduler(int shardCount = 0)
    {
        var count = shardCount > 0
            ? shardCount
            : Math.Clamp(Environment.ProcessorCount, MinShardCount, MaxShardCount);
        this._shards = new Shard[count];
        for (var i = 0; i < count; i++)
        {
            this._shards[i] = new Shard();
        }
    }

    /// <summary>
    /// Gets the process-wide shared walk scheduler.
    /// </summary>
    internal static WalkScheduler Shared { get; } = new();

    /// <summary>
    /// Gets the number of shards managed by this scheduler.
    /// </summary>
    internal int ShardCount => this._shards.Length;

    /// <summary>
    /// Gets the number of shards that currently own a live <see cref="Timer"/>.
    /// </summary>
    internal int ActiveTimerCount
    {
        get
        {
            var count = 0;
            foreach (var shard in this._shards)
            {
                if (shard.HasActiveTimer)
                {
                    count++;
                }
            }

            return count;
        }
    }

    /// <summary>
    /// Gets the total number of currently scheduled entries across all shards.
    /// </summary>
    internal int ScheduledCount
    {
        get
        {
            var count = 0;
            foreach (var shard in this._shards)
            {
                count += shard.ScheduledCount;
            }

            return count;
        }
    }

    /// <summary>
    /// Computes a clamped monotonic deadline timestamp from <paramref name="nowTimestamp"/> and <paramref name="delay"/>.
    /// </summary>
    /// <param name="nowTimestamp">The starting <see cref="Stopwatch.GetTimestamp"/> value.</param>
    /// <param name="delay">The positive delay to add.</param>
    /// <returns>The monotonic deadline timestamp.</returns>
    internal static long ComputeDueTimestamp(long nowTimestamp, TimeSpan delay)
    {
        if (delay <= TimeSpan.Zero)
        {
            return nowTimestamp;
        }

        var maxDelay = TimeSpan.FromMilliseconds(MaxTimerDueMs);
        var clampedDelay = delay > maxDelay ? maxDelay : delay;
        var deltaTicks = (long)Math.Ceiling(clampedDelay.TotalSeconds * Stopwatch.Frequency);
        if (deltaTicks <= 0)
        {
            return nowTimestamp;
        }

        return deltaTicks >= long.MaxValue - nowTimestamp
            ? long.MaxValue
            : nowTimestamp + deltaTicks;
    }

    /// <summary>
    /// Creates a reusable schedule entry permanently bound to one shard.
    /// </summary>
    /// <param name="onDue">The callback invoked with the scheduled generation when due.</param>
    /// <returns>The reusable schedule entry.</returns>
    internal Entry CreateEntry(Action<long> onDue)
    {
        var shardIndex = (int)((uint)Interlocked.Increment(ref this._nextShardIndex) % (uint)this._shards.Length);
        return new Entry(this._shards[shardIndex], onDue);
    }

    /// <summary>
    /// Schedules or reschedules <paramref name="entry"/> for <paramref name="dueTimestamp"/>.
    /// </summary>
    /// <param name="entry">The reusable entry.</param>
    /// <param name="dueTimestamp">The monotonic <see cref="Stopwatch.GetTimestamp"/> deadline.</param>
    /// <param name="generation">The walk generation associated with this deadline.</param>
    internal void Schedule(Entry entry, long dueTimestamp, long generation)
    {
        entry.Shard.Schedule(entry, dueTimestamp, generation);
    }

    /// <summary>
    /// Removes <paramref name="entry"/> from its shard heap if currently scheduled.
    /// </summary>
    /// <param name="entry">The reusable entry.</param>
    internal void Unschedule(Entry entry)
    {
        entry.Shard.Unschedule(entry);
    }

    /// <summary>
    /// Reusable per-walker schedule node owned by one <see cref="Shard"/>.
    /// </summary>
    internal sealed class Entry
    {
        /// <summary>
        /// Initializes a new instance of the <see cref="Entry"/> class.
        /// </summary>
        /// <param name="shard">The owning shard.</param>
        /// <param name="onDue">The callback invoked when the entry becomes due.</param>
        internal Entry(Shard shard, Action<long> onDue)
        {
            this.Shard = shard;
            this.OnDue = onDue;
        }

        /// <summary>
        /// Gets the shard that owns this entry.
        /// </summary>
        internal Shard Shard { get; }

        /// <summary>
        /// Gets the callback invoked when this entry becomes due.
        /// </summary>
        internal Action<long> OnDue { get; }

        /// <summary>
        /// Gets or sets the monotonic due timestamp.
        /// </summary>
        internal long DueTimestamp { get; set; }

        /// <summary>
        /// Gets or sets the walk generation associated with the current deadline.
        /// </summary>
        internal long ScheduledGeneration { get; set; }

        /// <summary>
        /// Gets or sets the current heap index, or -1 when not queued.
        /// </summary>
        internal int HeapIndex { get; set; } = -1;
    }

    /// <summary>
    /// Single shard owning a min-heap of due entries and at most one <see cref="Timer"/>.
    /// </summary>
    internal sealed class Shard
    {
        private readonly Lock _lock = new();
        private readonly List<Entry> _heap = [];
        private Timer? _timer;
        private long _armedFor = long.MaxValue;
        private bool _draining;

        /// <summary>
        /// Gets a value indicating whether this shard currently owns a live timer.
        /// </summary>
        internal bool HasActiveTimer
        {
            get
            {
                lock (this._lock)
                {
                    return this._timer is not null;
                }
            }
        }

        /// <summary>
        /// Gets the number of entries currently queued in this shard.
        /// </summary>
        internal int ScheduledCount
        {
            get
            {
                lock (this._lock)
                {
                    return this._heap.Count;
                }
            }
        }

        /// <summary>
        /// Inserts or updates <paramref name="entry"/> in the min-heap and arms the shard timer.
        /// </summary>
        /// <param name="entry">The entry to schedule.</param>
        /// <param name="dueTimestamp">The monotonic due timestamp.</param>
        /// <param name="generation">The walk generation associated with this deadline.</param>
        internal void Schedule(Entry entry, long dueTimestamp, long generation)
        {
            lock (this._lock)
            {
                entry.DueTimestamp = dueTimestamp;
                entry.ScheduledGeneration = generation;

                if (entry.HeapIndex >= 0)
                {
                    this.UpdateAt(entry.HeapIndex, entry);
                }
                else
                {
                    this.Push(entry);
                }

                this.Arm();
            }
        }

        /// <summary>
        /// Removes <paramref name="entry"/> from the min-heap if queued and updates the shard timer.
        /// </summary>
        /// <param name="entry">The entry to unschedule.</param>
        internal void Unschedule(Entry entry)
        {
            lock (this._lock)
            {
                if (entry.HeapIndex < 0)
                {
                    return;
                }

                this.RemoveAt(entry.HeapIndex);
                this.Arm();
            }
        }

        private void Arm()
        {
            if (this._draining)
            {
                return;
            }

            if (this._heap.Count == 0)
            {
                this._timer?.Dispose();
                this._timer = null;
                this._armedFor = long.MaxValue;
                return;
            }

            var due = this._heap[0].DueTimestamp;
            if (due == this._armedFor)
            {
                return;
            }

            var now = Stopwatch.GetTimestamp();
            long dueMs;
            if (due <= now)
            {
                dueMs = 0;
            }
            else
            {
                var remaining = Stopwatch.GetElapsedTime(now, due);
                dueMs = Math.Clamp((long)Math.Ceiling(remaining.TotalMilliseconds), 1, MaxTimerDueMs);
            }

            this._timer ??= new Timer(
                static state => ((Shard)state!).Drain(),
                this,
                Timeout.Infinite,
                Timeout.Infinite);
            this._armedFor = due;
            this._timer.Change(dueMs, Timeout.Infinite);
        }

        private void Drain()
        {
            lock (this._lock)
            {
                if (this._draining)
                {
                    return;
                }

                this._draining = true;
                this._armedFor = long.MaxValue;
            }

            try
            {
                // Bound drained entries per callback so one busy shard cannot starve the ThreadPool.
                for (var i = 0; i < MaxDrainBatchSize; i++)
                {
                    Entry? entry;
                    long generation;
                    lock (this._lock)
                    {
                        if (this._heap.Count == 0 || this._heap[0].DueTimestamp > Stopwatch.GetTimestamp())
                        {
                            break;
                        }

                        entry = this._heap[0];
                        generation = entry.ScheduledGeneration;
                        this.RemoveAt(0);
                    }

                    try
                    {
                        entry.OnDue(generation);
                    }
                    catch (Exception ex)
                    {
                        Trace.TraceError("Walk scheduler callback failed: {0}", ex);
                    }
                }
            }
            finally
            {
                lock (this._lock)
                {
                    this._draining = false;
                    this.Arm();
                }
            }
        }

        private void Push(Entry entry)
        {
            var index = this._heap.Count;
            this._heap.Add(entry);
            this.BubbleUp(index, entry);
        }

        private void UpdateAt(int index, Entry entry)
        {
            if (index > 0 && entry.DueTimestamp < this._heap[(index - 1) / 2].DueTimestamp)
            {
                this.BubbleUp(index, entry);
                return;
            }

            this.SiftDown(index, entry);
        }

        private void RemoveAt(int index)
        {
            this._heap[index].HeapIndex = -1;
            var last = this._heap[^1];
            this._heap.RemoveAt(this._heap.Count - 1);
            if (index == this._heap.Count)
            {
                return;
            }

            this.UpdateAt(index, last);
        }

        private void BubbleUp(int index, Entry entry)
        {
            while (index > 0)
            {
                var parent = (index - 1) / 2;
                if (this._heap[parent].DueTimestamp <= entry.DueTimestamp)
                {
                    break;
                }

                this.Put(index, this._heap[parent]);
                index = parent;
            }

            this.Put(index, entry);
        }

        private void SiftDown(int index, Entry entry)
        {
            for (var child = (index * 2) + 1; child < this._heap.Count; child = (index * 2) + 1)
            {
                if (child + 1 < this._heap.Count && this._heap[child + 1].DueTimestamp < this._heap[child].DueTimestamp)
                {
                    child++;
                }

                if (entry.DueTimestamp <= this._heap[child].DueTimestamp)
                {
                    break;
                }

                this.Put(index, this._heap[child]);
                index = child;
            }

            this.Put(index, entry);
        }

        private void Put(int index, Entry entry)
        {
            this._heap[index] = entry;
            entry.HeapIndex = index;
        }
    }
}
