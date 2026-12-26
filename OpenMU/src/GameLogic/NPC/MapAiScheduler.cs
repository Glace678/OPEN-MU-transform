// <copyright file="MapAiScheduler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 用分片调度器推进同图 NPC 的 AI 更新。
// MapAiScheduler 的注册及调度接口
// 与地图生命周期和 NPC 智能实现协作。
// 维持分片所有权、取消和到期顺序。

namespace MUnique.OpenMU.GameLogic.NPC;

using System.Diagnostics;
using System.Threading;

/// <summary>Map-local, sharded monotonic deadline queues. Only nonempty shards own a timer.</summary>
internal sealed class MapAiScheduler
{
    private static readonly AsyncLocal<Shard?> ExecutingShard = new();

    private readonly Shard[] _shards = [new(), new(), new(), new()];

    internal Registration Schedule(ushort id, TimeSpan period, Func<CancellationToken, ValueTask> tick)
    {
        long ms = Math.Clamp((long)Math.Ceiling(period.TotalMilliseconds), 0, int.MaxValue - 100);
        // A stable hash rather than scheduling the whole spawn wave at the same instant.
        long jitter = ((uint)id * 2654435761U >> 16) % (uint)(ms == 0 ? 100 : Math.Min(ms, 100));
        return this._shards[id % this._shards.Length].Add(ms, jitter, tick);
    }

    internal Task StopAsync()
    {
        // A combat callback can finish the very map whose tick it is running. In that case
        // cancel everything now without awaiting our own stack. External callers still drain.
        bool reentrant = ExecutingShard.Value is { } current && Array.IndexOf(this._shards, current) >= 0;
        var drain = Task.WhenAll(this._shards.Select(s => s.StopAsync()));
        return reentrant ? Task.CompletedTask : drain;
    }

    internal sealed class Registration : IThreadPoolWorkItem
    {
        private readonly CancellationTokenSource _source = new();
        private int _offloadRemaining;

        internal Registration(Shard shard, long period, Func<CancellationToken, ValueTask> tick)
        {
            this.Shard = shard;
            this.Period = period;
            this.Tick = tick;
            this.Token = this._source.Token;
        }

        internal CancellationToken Token { get; }

        internal Shard Shard { get; }

        internal Func<CancellationToken, ValueTask> Tick { get; }

        internal long Period { get; }

        internal long Due { get; set; }

        internal int Index { get; set; } = -1;

        internal bool Running { get; set; }

        internal bool Stopped { get; set; }

        internal TaskCompletionSource? Drained { get; set; }

        internal bool ShouldOffload => Volatile.Read(ref this._offloadRemaining) > 0;

        void IThreadPoolWorkItem.Execute() => this.Shard.ExecuteOffloaded(this);

        internal void MarkSlow(int budget) => Volatile.Write(ref this._offloadRemaining, budget);

        internal void RecordOffloadedDuration(long elapsedMs, long thresholdMs, int budget)
        {
            if (elapsedMs >= thresholdMs)
            {
                Volatile.Write(ref this._offloadRemaining, budget);
                return;
            }

            int remaining = Volatile.Read(ref this._offloadRemaining);
            if (remaining > 0)
            {
                Volatile.Write(ref this._offloadRemaining, remaining - 1);
            }
        }

        internal Task Stop()
        {
            // Cancellation callbacks may call application code. Never run them inside the queue lock.
            var drained = this.Shard.Remove(this);
            var cancelled = this._source.CancelAsync();
            return cancelled.IsCompletedSuccessfully ? drained : Task.WhenAll(cancelled, drained);
        }
    }

    internal sealed class Shard
    {
        private const int SlowOffloadBudget = 8;
        private const long SlowTickThresholdMs = 2;

        private readonly List<Registration> _heap = [];
        private readonly HashSet<Registration> _active = [];
        private Timer? _timer;
        private long _armedFor = long.MaxValue;
        private bool _draining;
        private bool _closed;

        internal Registration Add(long period, long jitter, Func<CancellationToken, ValueTask> tick)
        {
            var registration = new Registration(this, period, tick) { Due = Environment.TickCount64 + period + jitter };
            lock (this._heap)
            {
                if (!this._closed)
                {
                    this._active.Add(registration);
                    this.Push(registration);
                    this.Arm();
                    return registration;
                }
            }

            _ = registration.Stop();
            return registration;
        }

        internal async Task StopAsync()
        {
            Registration[] registrations;
            lock (this._heap)
            {
                this._closed = true;
                registrations = [.. this._active];
            }

            await Task.WhenAll(registrations.Select(r => r.Stop())).ConfigureAwait(false);
        }

        internal Task Remove(Registration r)
        {
            lock (this._heap)
            {
                r.Stopped = true;
                if (r.Index >= 0)
                {
                    this.RemoveAt(r.Index);
                }

                if (r.Running)
                {
                    this.Arm();
                    return (r.Drained ??= new(TaskCreationOptions.RunContinuationsAsynchronously)).Task;
                }

                this._active.Remove(r);
                this.Arm();
                return Task.CompletedTask;
            }
        }

        // All heap state and timer rearming are protected by the same short, synchronous lock.
        private void Arm()
        {
            if (this._draining)
            {
                return;
            }

            if (this._heap.Count == 0)
            {
                if (this._active.Count == 0 || this._closed)
                {
                    this._timer?.Dispose();
                    this._timer = null;
                }
                else if (this._armedFor != long.MaxValue)
                {
                    this._timer?.Change(Timeout.Infinite, Timeout.Infinite);
                }

                this._armedFor = long.MaxValue;
                return;
            }

            long due = this._heap[0].Due;
            if (due == this._armedFor)
            {
                return;
            }

            this._timer ??= new Timer(static state => ((Shard)state!).Drain(), this, Timeout.Infinite,
                Timeout.Infinite);
            this._armedFor = due;
            this._timer.Change(Math.Max(1, due - Environment.TickCount64), Timeout.Infinite);
        }

        private void Drain()
        {
            lock (this._heap)
            {
                if (this._draining)
                {
                    return;
                }

                this._draining = true;
                this._armedFor = long.MaxValue;
            }

            var previous = ExecutingShard.Value;
            ExecutingShard.Value = this;
            long now = Environment.TickCount64;
            try
            {
                // Do not monopolize the thread pool or await slow I/O ahead of another NPC.
                for (int i = 0; i < 64; i++)
                {
                    Registration r;
                    lock (this._heap)
                    {
                        if (this._heap.Count == 0 || this._heap[0].Due > now)
                        {
                            break;
                        }

                        r = this._heap[0];
                        this.RemoveAt(0);
                        r.Running = true;
                    }

                    now = this.Dispatch(r, now);
                }
            }
            finally
            {
                ExecutingShard.Value = previous;
                lock (this._heap)
                {
                    this._draining = false;
                    this.Arm();
                }
            }
        }

        internal void ExecuteOffloaded(Registration r)
        {
            var previous = ExecutingShard.Value;
            ExecutingShard.Value = this;
            long startMs = Environment.TickCount64;
            try
            {
                _ = this.RunAsync(r);
            }
            finally
            {
                ExecutingShard.Value = previous;
                long elapsedMs = Environment.TickCount64 - startMs;
                r.RecordOffloadedDuration(elapsedMs, SlowTickThresholdMs, SlowOffloadBudget);
            }
        }

        private long Dispatch(Registration r, long startMs)
        {
            if (r.ShouldOffload)
            {
                // Avoid head-of-line blocking on the shard timer thread without capturing ExecutionContext.
                ThreadPool.UnsafeQueueUserWorkItem(r, preferLocal: false);
                return Environment.TickCount64;
            }

            _ = this.RunAsync(r);
            long afterMs = Environment.TickCount64;
            if (afterMs - startMs >= SlowTickThresholdMs)
            {
                r.MarkSlow(SlowOffloadBudget);
            }

            return afterMs;
        }

        private async ValueTask RunAsync(Registration r)
        {
            try
            {
                if (!r.Token.IsCancellationRequested)
                {
                    await r.Tick(r.Token).ConfigureAwait(false);
                }
            }
            catch (OperationCanceledException) when (r.Token.IsCancellationRequested)
            {
            }
            catch (Exception ex)
            {
                Trace.TraceError("Map AI tick failed: {0}", ex);
            }
            finally
            {
                lock (this._heap)
                {
                    r.Running = false;
                    if (r.Stopped || r.Period == 0)
                    {
                        this._active.Remove(r);
                        r.Drained?.TrySetResult();
                    }
                    else
                    {
                        // Fixed rate without replaying missed ticks after a stall.
                        var now = Environment.TickCount64;
                        r.Due += (1 + (Math.Max(now - r.Due, 0) / r.Period)) * r.Period;
                        this.Push(r);
                    }

                    this.Arm();
                }
            }
        }

        private void Push(Registration r)
        {
            int index = this._heap.Count;
            this._heap.Add(r);
            this.BubbleUp(index, r);
        }

        private void RemoveAt(int index)
        {
            this._heap[index].Index = -1;
            var last = this._heap[^1];
            this._heap.RemoveAt(this._heap.Count - 1);
            if (index == this._heap.Count)
            {
                return;
            }

            if (index > 0 && last.Due < this._heap[(index - 1) / 2].Due)
            {
                this.BubbleUp(index, last);
                return;
            }

            for (int child = (index * 2) + 1; child < this._heap.Count; child = (index * 2) + 1)
            {
                if (child + 1 < this._heap.Count && this._heap[child + 1].Due < this._heap[child].Due)
                {
                    child++;
                }

                if (last.Due <= this._heap[child].Due)
                {
                    break;
                }

                this.Put(index, this._heap[child]);
                index = child;
            }

            this.Put(index, last);
        }

        private void BubbleUp(int index, Registration r)
        {
            while (index > 0)
            {
                int parent = (index - 1) / 2;
                if (this._heap[parent].Due <= r.Due)
                {
                    break;
                }

                this.Put(index, this._heap[parent]);
                index = parent;
            }

            this.Put(index, r);
        }

        private void Put(int i, Registration r)
        {
            this._heap[i] = r;
            r.Index = i;
        }
    }
}
