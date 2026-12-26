// <copyright file="AoiDelivery.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Diagnostics;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks.Sources;

/// <summary>
/// Commit visibility changes before calling user code. Each recipient consumes its own FIFO,
/// shared across maps, so an old leave cannot overtake a new enter. Unrelated recipients progress independently.
/// </summary>
internal sealed class AoiDelivery
{
    private const int MaxPooledDeliveries = 64;
    private const int MaxPooledCompletions = 128;
    private const int MaxRetainedStartersCapacity = 2048;

    private static readonly ConditionalWeakTable<IBucketMapObserver, Mailbox> Mailboxes = new();
    private static readonly AsyncLocal<Scope?> CurrentCallback = new();
    private static readonly BoundedPool<AoiDelivery> DeliveryPool = new(MaxPooledDeliveries);
    private static readonly BoundedPool<Completion> CompletionPool = new(MaxPooledCompletions);

    private readonly List<Mailbox> _starters = [];
    private Completion? _completion;
    private int _leaseId;
    private bool _root;
    private int _flushed;

    private AoiDelivery()
    {
    }

    /// <summary>Provides direct O(1) access to a cached delivery mailbox on internal observers.</summary>
    internal interface IAoiMailboxHolder
    {
        /// <summary>Gets the cached delivery mailbox for this observer.</summary>
        Mailbox AoiMailbox { get; }
    }

    /// <summary>The adapter callback associated with a committed visibility change.</summary>
    internal enum Kind
    {
        /// <summary>One moving entity entered a watched bucket.</summary>
        Added,

        /// <summary>One moving entity left a watched bucket.</summary>
        Removed,

        /// <summary>The observer entered a new set of buckets.</summary>
        Entered,

        /// <summary>The observer left a set of buckets.</summary>
        Left,
    }

    /// <summary>Creates a mailbox bound to an internal observer.</summary>
    /// <param name="observer">The observer owned by the mailbox.</param>
    /// <returns>The created mailbox instance.</returns>
    internal static Mailbox CreateMailbox(IBucketMapObserver observer) => new(observer);

    /// <summary>Rents an initialized <see cref="AoiDelivery"/> batch with a transitive receipt.</summary>
    /// <returns>A pooled or newly allocated delivery batch.</returns>
    internal static AoiDelivery Rent()
    {
        var delivery = DeliveryPool.TryRent() ?? new AoiDelivery();
        delivery.Initialize();
        return delivery;
    }

    /// <summary>Queues a committed change while the map still orders its mutations.</summary>
    /// <param name="observer">The observer receiving the change.</param>
    /// <param name="kind">The appropriate callback.</param>
    /// <param name="item">A single changed entity, if applicable.</param>
    /// <param name="group">An immutable group of changed entities, if applicable.</param>
    internal void Post(IBucketMapObserver observer, Kind kind, ILocateable? item = null, ILocateable[]? group = null)
    {
        var box = observer is IAoiMailboxHolder holder
            ? holder.AoiMailbox
            : Mailboxes.GetValue(observer, static o => new(o));
        var completion = this._completion!;
        completion.Add();
        lock (box.Queue)
        {
            box.Queue.Enqueue(new(kind, item, group, completion, this._leaseId));
            if (!box.Running)
            {
                box.Running = true;
                this._starters.Add(box);
            }
        }
    }

    /// <summary>Starts pending mailboxes; external callers wait for all causally nested notifications.</summary>
    /// <returns>The transitive receipt, or an immediate return to a reentrant callback.</returns>
    internal ValueTask FlushAsync()
    {
        var completion = this._completion!;
        bool isRoot = this._root;
        short token = isRoot ? completion.Version : default;
        this.Start();
        this.ReturnToPool();

        // The inner callback cannot await its own FIFO; its root owns the transitive receipt.
        return isRoot ? new ValueTask(completion, token) : ValueTask.CompletedTask;
    }

    /// <summary>Starts pending recipients exactly once, outside the topology lock.</summary>
    internal void Start()
    {
        if (Interlocked.Exchange(ref this._flushed, 1) == 0)
        {
            var starters = this._starters;
            for (int i = 0; i < starters.Count; i++)
            {
                _ = starters[i].RunAsync();
            }

            starters.Clear();
            this._completion!.Finish(null);
        }
    }

    private void Initialize()
    {
        var scope = CurrentCallback.Value;
        if (scope is not null && scope.TryReserveGroup(out var existing, out int leaseId))
        {
            this._completion = existing;
            this._leaseId = leaseId;
            this._root = false;
        }
        else
        {
            this._completion = Completion.Rent(out leaseId);
            this._leaseId = leaseId;
            this._root = true;
        }

        this._flushed = 0;
    }

    private void ReturnToPool()
    {
        this._completion = null;
        this._leaseId = 0;
        this._root = false;
        this._flushed = 0;
        if (this._starters.Capacity <= MaxRetainedStartersCapacity)
        {
            DeliveryPool.Return(this);
        }
    }

    internal readonly record struct Notice(
        Kind Kind,
        ILocateable? Item,
        ILocateable[]? Group,
        Completion Receipt,
        int LeaseId);

    internal sealed class BoundedPool<T>(int capacity)
        where T : class
    {
        private readonly T?[] _items = new T?[capacity];
        private T? _fastItem;

        internal T? TryRent()
        {
            var item = this._fastItem;
            if (item is not null && Interlocked.CompareExchange(ref this._fastItem, null, item) == item)
            {
                return item;
            }

            var items = this._items;
            for (int i = 0; i < items.Length; i++)
            {
                item = items[i];
                if (item is not null && Interlocked.CompareExchange(ref items[i], null, item) == item)
                {
                    return item;
                }
            }

            return null;
        }

        internal void Return(T item)
        {
            if (this._fastItem is null && Interlocked.CompareExchange(ref this._fastItem, item, null) is null)
            {
                return;
            }

            var items = this._items;
            for (int i = 0; i < items.Length; i++)
            {
                if (items[i] is null && Interlocked.CompareExchange(ref items[i], item, null) is null)
                {
                    return;
                }
            }
        }
    }

    internal sealed class Completion : IValueTaskSource
    {
        private ManualResetValueTaskSourceCore<bool> _core;
        private Exception? _firstError;
        private long _state;

        private Completion()
        {
            this._core.RunContinuationsAsynchronously = true;
        }

        internal short Version => this._core.Version;

        internal static Completion Rent(out int leaseId)
        {
            var completion = CompletionPool.TryRent() ?? new Completion();
            long nextLease = ((completion._state >> 32) + 1) & 0xFFFF_FFFFL;
            leaseId = (int)nextLease;
            completion._firstError = null;
            Volatile.Write(ref completion._state, (nextLease << 32) | 1L);
            return completion;
        }

        internal void Add() => Interlocked.Increment(ref this._state);

        internal bool TryReserve(int expectedLeaseId)
        {
            long state = Volatile.Read(ref this._state);
            while ((int)(state >> 32) == expectedLeaseId && (uint)state > 0)
            {
                long prior = Interlocked.CompareExchange(ref this._state, state + 1, state);
                if (prior == state)
                {
                    return true;
                }

                state = prior;
            }

            return false;
        }

        internal void Finish(Exception? error)
        {
            if (error is not null)
            {
                Interlocked.CompareExchange(ref this._firstError, error, null);
            }

            long after = Interlocked.Decrement(ref this._state);
            if ((uint)after != 0)
            {
                return;
            }

            if (Volatile.Read(ref this._firstError) is { } failure)
            {
                this._core.SetException(failure);
            }
            else
            {
                this._core.SetResult(true);
            }
        }

        void IValueTaskSource.GetResult(short token)
        {
            try
            {
                this._core.GetResult(token);
            }
            finally
            {
                this._firstError = null;
                this._core.Reset();
                CompletionPool.Return(this);
            }
        }

        ValueTaskSourceStatus IValueTaskSource.GetStatus(short token) => this._core.GetStatus(token);

        void IValueTaskSource.OnCompleted(
            Action<object?> continuation,
            object? state,
            short token,
            ValueTaskSourceOnCompletedFlags flags)
            => this._core.OnCompleted(continuation, state, token, flags);
    }

    private sealed class Scope
    {
        private Completion? _group;
        private int _leaseId;
        private int _active;

        internal void Open(Completion group, int leaseId)
        {
            Volatile.Write(ref this._group, group);
            Volatile.Write(ref this._leaseId, leaseId);
            Volatile.Write(ref this._active, 1);
        }

        internal void Close()
        {
            Volatile.Write(ref this._active, 0);
            Volatile.Write(ref this._group, null);
        }

        internal bool TryReserveGroup(out Completion? group, out int leaseId)
        {
            if (Volatile.Read(ref this._active) == 0)
            {
                group = null;
                leaseId = 0;
                return false;
            }

            var candidate = Volatile.Read(ref this._group);
            int candidateLease = Volatile.Read(ref this._leaseId);
            if (candidate is not null && candidate.TryReserve(candidateLease))
            {
                group = candidate;
                leaseId = candidateLease;
                return true;
            }

            group = null;
            leaseId = 0;
            return false;
        }
    }

    /// <summary>Per-recipient FIFO queue draining committed AOI notices without holding map locks.</summary>
    internal sealed class Mailbox(IBucketMapObserver observer)
    {
        private readonly Scope _scope = new();

        internal Queue<Notice> Queue { get; } = new();

        internal bool Running { get; set; }

        internal async Task RunAsync()
        {
            while (true)
            {
                Notice notice;
                lock (this.Queue)
                {
                    if (!this.Queue.TryDequeue(out notice))
                    {
                        this.Running = false;
                        return;
                    }
                }

                var parent = CurrentCallback.Value;
                this._scope.Open(notice.Receipt, notice.LeaseId);
                CurrentCallback.Value = this._scope;
                Exception? error = null;
                try
                {
                    await (notice.Kind switch
                    {
                        Kind.Added => observer.LocateableAddedAsync(notice.Item!),
                        Kind.Removed => observer.LocateableRemovedAsync(notice.Item!),
                        Kind.Entered => observer.NewLocateablesInScopeAsync(notice.Group!),
                        _ => observer.LocateablesOutOfScopeAsync(notice.Group!),
                    }).ConfigureAwait(false);
                }
                catch (Exception ex)
                {
                    Trace.TraceError("AOI notification failed: {0}", ex);
                    error = ex;
                }
                finally
                {
                    this._scope.Close();
                    CurrentCallback.Value = parent;
                    notice.Receipt.Finish(error);
                }
            }
        }
    }
}
