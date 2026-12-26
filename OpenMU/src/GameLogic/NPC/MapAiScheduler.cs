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

/// <summary>Map-local, sharded monotonic deadline queues. Shards reuse one lazy timer until stopped.</summary>
internal sealed class MapAiScheduler
{
    private const int MaxJitterMs = 2000;
    private const int ZeroPeriodJitterMs = 100;

    private static readonly AsyncLocal<ExecutionScope?> ExecutingTick = new();

    private readonly Shard[] _shards = [new(), new(), new(), new()];

    internal static long ComputeJitterMs(ushort id, long periodMs)
    {
        long jitterSpanMs = periodMs <= 0 ? ZeroPeriodJitterMs : Math.Min(periodMs, MaxJitterMs);
        return ((uint)id * 2654435761U >> 16) % (uint)jitterSpanMs;
    }

    internal Registration Schedule(ushort id, TimeSpan period, Func<CancellationToken, ValueTask> tick)
    {
        long periodMs = Math.Clamp((long)Math.Ceiling(period.TotalMilliseconds), 0, int.MaxValue - MaxJitterMs);
        // Spread spawn-wave phases deterministically across the period while capping delay for very long periods.
        long jitterMs = ComputeJitterMs(id, periodMs);
        return this._shards[id % this._shards.Length].Add(periodMs, jitterMs, tick);
    }

    internal Task StopAsync()
    {
        // A combat callback can finish the very map whose tick it is running. Skip awaiting
        // only the caller's own active registration so sibling registrations and shards drain.
        Registration? skipRegistration = ExecutingTick.Value is { IsActive: true } scope
            && Array.IndexOf(this._shards, scope.Registration.Shard) >= 0
            ? scope.Registration
            : null;
        return Task.WhenAll(this._shards.Select(s => s.StopAsync(skipRegistration)));
    }

    private static void ObserveFaults(Task task)
    {
        if (task.IsCompletedSuccessfully)
        {
            return;
        }

        _ = task.ContinueWith(
            static t => Trace.TraceError("Map AI scheduler stop failed: {0}", t.Exception),
            CancellationToken.None,
            TaskContinuationOptions.OnlyOnFaulted | TaskContinuationOptions.ExecuteSynchronously,
            TaskScheduler.Default);
    }

    internal sealed class Registration : IThreadPoolWorkItem
    {
        internal static readonly Registration Closed = new();

        private static readonly Func<CancellationToken, ValueTask> NoOpTick = static _ => ValueTask.CompletedTask;

        private readonly CancellationTokenSource? _source;
        private int _cancelStarted;
        private int _sourceDisposed;
        private Task? _stopTask;
        private TaskCompletionSource? _stopWaiter;
        private int _offloadRemaining;
        private volatile bool _stopped;

        internal Registration(Shard shard, long period, Func<CancellationToken, ValueTask> tick)
        {
            this._source = new CancellationTokenSource();
            this.Shard = shard;
            this.Period = period;
            this.Tick = tick;
            this.Token = this._source.Token;
        }

        private Registration()
        {
            this.Shard = null!;
            this.Tick = NoOpTick;
            this.Token = new CancellationToken(canceled: true);
            this.Stopped = true;
        }

        internal CancellationToken Token { get; }

        internal Shard Shard { get; }

        internal Func<CancellationToken, ValueTask> Tick { get; }

        internal long Period { get; }

        internal long Due { get; set; }

        internal ulong Sequence { get; set; }

        internal int Index { get; set; } = -1;

        internal bool Running { get; set; }

        internal bool Stopped
        {
            get => this._stopped;
            set => this._stopped = value;
        }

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
            if (this._source is null)
            {
                return Task.CompletedTask;
            }

            // Cancellation callbacks may call application code. Never run them inside the queue lock.
            var drained = this.Shard.Remove(this);
            if (Interlocked.Exchange(ref this._cancelStarted, 1) != 0)
            {
                return this.WaitForStopCompletion();
            }

            var cancelled = this._source.CancelAsync();
            if (cancelled.IsCompletedSuccessfully && drained.IsCompletedSuccessfully)
            {
                this.DisposeSource();
                this.PublishStopTask(Task.CompletedTask);
                return Task.CompletedTask;
            }

            var stopTask = this.CompleteStopAndDisposeAsync(drained, cancelled);
            this.PublishStopTask(stopTask);
            return stopTask;
        }

        private void PublishStopTask(Task stopTask)
        {
            _ = Interlocked.Exchange(ref this._stopTask, stopTask);
            if (Volatile.Read(ref this._stopWaiter) is { } waiter)
            {
                LinkWaiter(stopTask, waiter);
            }
        }

        private Task WaitForStopCompletion()
        {
            if (Volatile.Read(ref this._stopTask) is { } existing)
            {
                return existing;
            }

            var waiter = Volatile.Read(ref this._stopWaiter);
            if (waiter is null)
            {
                var created = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
                waiter = Interlocked.CompareExchange(ref this._stopWaiter, created, null) ?? created;
            }

            if (Volatile.Read(ref this._stopTask) is { } published)
            {
                LinkWaiter(published, waiter);
                return published;
            }

            return waiter.Task;
        }

        private static void LinkWaiter(Task source, TaskCompletionSource waiter)
        {
            if (source.IsCompleted)
            {
                CompleteWaiter(source, waiter);
                return;
            }

            _ = source.ContinueWith(
                static (task, state) => CompleteWaiter(task, (TaskCompletionSource)state!),
                waiter,
                CancellationToken.None,
                TaskContinuationOptions.ExecuteSynchronously,
                TaskScheduler.Default);
        }

        private static void CompleteWaiter(Task source, TaskCompletionSource waiter)
        {
            if (source.IsFaulted)
            {
                waiter.TrySetException(source.Exception!.InnerExceptions);
            }
            else if (source.IsCanceled)
            {
                waiter.TrySetCanceled();
            }
            else
            {
                waiter.TrySetResult();
            }
        }

        private async Task CompleteStopAndDisposeAsync(Task drained, Task cancelled)
        {
            try
            {
                if (!drained.IsCompletedSuccessfully)
                {
                    await drained.ConfigureAwait(false);
                }

                if (!cancelled.IsCompletedSuccessfully)
                {
                    await cancelled.ConfigureAwait(false);
                }
            }
            finally
            {
                this.DisposeSource();
            }
        }

        private void DisposeSource()
        {
            if (Interlocked.Exchange(ref this._sourceDisposed, 1) == 0)
            {
                this._source?.Dispose();
            }
        }
    }

    internal sealed class Shard
    {
        private const int IdleHeapCapacityThreshold = 64;
        private const int DrainBatchSize = 64;
        private const long ImmediateQueued = long.MinValue;
        private const int SlowOffloadBudget = 8;
        private const long SlowTickThresholdMs = 2;

        private readonly List<Registration> _heap = [];
        private readonly HashSet<Registration> _active = [];
        private readonly Registration?[] _drainBatch = new Registration?[DrainBatchSize];
        private Timer? _timer;
        private long _armedFor = long.MaxValue;
        private ulong _nextSequence;
        private bool _draining;
        private bool _closed;

        internal Registration Add(long period, long jitter, Func<CancellationToken, ValueTask> tick)
        {
            if (Volatile.Read(ref this._closed))
            {
                return Registration.Closed;
            }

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

        internal async Task StopAsync(Registration? skipRegistration = null)
        {
            Registration[] registrations;
            lock (this._heap)
            {
                Volatile.Write(ref this._closed, true);
                this.Arm();
                registrations = [.. this._active];
            }

            List<Task>? pending = null;
            foreach (var registration in registrations)
            {
                var stopTask = registration.Stop();
                if (ReferenceEquals(registration, skipRegistration))
                {
                    ObserveFaults(stopTask);
                    continue;
                }

                pending ??= new List<Task>(registrations.Length);
                pending.Add(stopTask);
            }

            if (pending is not null)
            {
                await Task.WhenAll(pending).ConfigureAwait(false);
            }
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

        private static bool IsBefore(Registration a, Registration b)
            => a.Due < b.Due || (a.Due == b.Due && a.Sequence < b.Sequence);

        // All heap state and timer rearming are protected by the same short, synchronous lock.
        private void Arm()
        {
            if (this._closed)
            {
                this._timer?.Dispose();
                this._timer = null;
                if (this._heap.Count == 0
                    && this._active.Count == 0
                    && this._heap.Capacity > IdleHeapCapacityThreshold)
                {
                    this._heap.TrimExcess();
                }

                this._armedFor = long.MaxValue;
                return;
            }

            if (this._draining)
            {
                return;
            }

            if (this._heap.Count == 0)
            {
                if (this._armedFor != long.MaxValue)
                {
                    this._timer?.Change(Timeout.Infinite, Timeout.Infinite);
                }

                if (this._active.Count == 0 && this._heap.Capacity > IdleHeapCapacityThreshold)
                {
                    this._heap.TrimExcess();
                }

                this._armedFor = long.MaxValue;
                return;
            }

            long due = this._heap[0].Due;
            long now = Environment.TickCount64;
            if (due <= now)
            {
                if (this._armedFor == ImmediateQueued)
                {
                    return;
                }

                this._armedFor = ImmediateQueued;
                ThreadPool.UnsafeQueueUserWorkItem(static shard => shard.Drain(), this, preferLocal: false);
                return;
            }

            if (due == this._armedFor || this._armedFor == ImmediateQueued)
            {
                return;
            }

            this._timer ??= new Timer(
                static state => ((Shard)state!).Drain(),
                this,
                Timeout.Infinite,
                Timeout.Infinite);
            this._armedFor = due;
            this._timer.Change(due - now, Timeout.Infinite);
        }

        private int PopDueBatchLocked()
        {
            long now = Environment.TickCount64;
            int count = 0;
            while (count < DrainBatchSize && this._heap.Count > 0 && this._heap[0].Due <= now)
            {
                var r = this._heap[0];
                this.RemoveAt(0);
                r.Running = true;
                this._drainBatch[count++] = r;
            }

            return count;
        }

        private void Drain()
        {
            int batchCount;
            lock (this._heap)
            {
                if (this._draining || this._closed)
                {
                    return;
                }

                this._draining = true;
                this._armedFor = long.MaxValue;
                batchCount = this.PopDueBatchLocked();
                if (batchCount == 0)
                {
                    this._draining = false;
                    this.Arm();
                    return;
                }
            }

            try
            {
                // Do not monopolize the thread pool or await slow I/O ahead of another NPC.
                for (int i = 0; i < batchCount; i++)
                {
                    this.Dispatch(this._drainBatch[i]!);
                }
            }
            finally
            {
                Array.Clear(this._drainBatch, 0, batchCount);
                lock (this._heap)
                {
                    this._draining = false;
                    this.Arm();
                }
            }
        }

        internal void ExecuteOffloaded(Registration r) => _ = this.RunAsync(r, offloaded: true);

        private void Dispatch(Registration r)
        {
            if (!r.Stopped && !r.Token.IsCancellationRequested && r.ShouldOffload)
            {
                // Avoid head-of-line blocking on the shard timer thread without capturing ExecutionContext.
                ThreadPool.UnsafeQueueUserWorkItem(r, preferLocal: false);
                return;
            }

            _ = this.RunAsync(r, offloaded: false);
        }

        private static ValueTask InvokeAndMeasureTickAsync(Registration r, bool offloaded)
        {
            long startMs = Environment.TickCount64;
            try
            {
                return r.Tick(r.Token);
            }
            finally
            {
                long elapsedMs = Environment.TickCount64 - startMs;
                if (offloaded)
                {
                    r.RecordOffloadedDuration(elapsedMs, SlowTickThresholdMs, SlowOffloadBudget);
                }
                else if (elapsedMs >= SlowTickThresholdMs)
                {
                    r.MarkSlow(SlowOffloadBudget);
                }
            }
        }

        private async ValueTask RunAsync(Registration r, bool offloaded)
        {
            ExecutionScope? scope = null;
            ExecutionScope? previous = null;
            try
            {
                if (!r.Stopped && !r.Token.IsCancellationRequested)
                {
                    scope = new ExecutionScope(r);
                    previous = ExecutingTick.Value;
                    ExecutingTick.Value = scope;
                    await InvokeAndMeasureTickAsync(r, offloaded).ConfigureAwait(false);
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
                if (scope is not null)
                {
                    scope.Complete();
                    ExecutingTick.Value = previous;
                }

                this.FinishRun(r);
            }
        }

        private void FinishRun(Registration r)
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

        private void Push(Registration r)
        {
            r.Sequence = ++this._nextSequence;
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

            if (index > 0 && IsBefore(last, this._heap[(index - 1) / 2]))
            {
                this.BubbleUp(index, last);
                return;
            }

            for (int child = (index * 2) + 1; child < this._heap.Count; child = (index * 2) + 1)
            {
                if (child + 1 < this._heap.Count && IsBefore(this._heap[child + 1], this._heap[child]))
                {
                    child++;
                }

                if (!IsBefore(this._heap[child], last))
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
                if (!IsBefore(r, this._heap[parent]))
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

    private sealed class ExecutionScope(Registration registration)
    {
        private volatile bool _active = true;

        internal Registration Registration { get; } = registration;

        internal bool IsActive => this._active;

        internal void Complete() => this._active = false;
    }
}
