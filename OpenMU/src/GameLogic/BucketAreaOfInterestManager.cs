// <copyright file="BucketAreaOfInterestManager.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 原子更新地图桶成员并收集观察者变更。
// Commit、Apply
// GameMap 持拓扑锁；AoiDelivery 在锁外发送。
// 陈旧行走不能恢复已移除对象或覆盖新的目的地。
namespace MUnique.OpenMU.GameLogic;

using System.Runtime.ExceptionServices;
using System.Threading;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;

/// <summary>Atomic spatial transitions with immutable, ordered notifications outside the topology lock.</summary>
internal sealed class BucketAreaOfInterestManager : IAreaOfInterestManager
{
    private const int WatcherPoolCapacity = 64;
    private const int PooledWatcherTrimCapacity = 4;
    private const int PooledWatcherMaxCapacity = 7;
    private const int HotspotTrimMinCapacity = 64;
    private const int HotspotTrimShrinkDivisor = 4;

    private readonly BucketMap<ILocateable> _map;
    private readonly Dictionary<ILocateable, Bucket<ILocateable>> _members = new(ReferenceEqualityComparer.Instance);
    private readonly Dictionary<Bucket<ILocateable>, HashSet<IBucketMapObserver>> _watchers = new(
        ReferenceEqualityComparer.Instance);

    private readonly Dictionary<IBucketMapObserver, Bucket<ILocateable>[]> _watched = new(
        ReferenceEqualityComparer.Instance);

    private readonly Stack<HashSet<IBucketMapObserver>> _watcherPool = new();

    /// <summary>Initializes a new instance of the <see cref="BucketAreaOfInterestManager"/> class.</summary>
    /// <param name="chunkSize">The edge length of a spatial bucket.</param>
    internal BucketAreaOfInterestManager(int chunkSize) =>
        this._map = new(0x100, true, chunkSize / 2, chunkSize);

    /// <summary>Gets the lock shared by topology mutations and map membership.</summary>
    internal object Gate { get; } = new();

    /// <summary>Gets the comparer used by the watcher bucket dictionary.</summary>
    internal IEqualityComparer<Bucket<ILocateable>> WatchersComparer => this._watchers.Comparer;

    /// <summary>Gets the number of empty watcher sets currently retained in the pool.</summary>
    internal int WatcherPoolCount
    {
        get
        {
            lock (this.Gate)
            {
                return this._watcherPool.Count;
            }
        }
    }

    /// <inheritdoc/>
    public ValueTask AddObjectAsync(ILocateable obj) => this.ApplyAsync(obj, obj.Position, null, remove: false);

    /// <inheritdoc/>
    public ValueTask RemoveObjectAsync(ILocateable obj) => this.ApplyAsync(obj, default, null, remove: true);

    /// <inheritdoc/>
    public ValueTask MoveObjectAsync(ILocateable obj, Point target, AsyncLock moveLock, MoveType moveType) =>
        this.MoveIfCurrentAsync(obj, target, moveLock, moveType, default, null);

    /// <inheritdoc/>
    public IEnumerable<ILocateable> GetInRange(Point point, int range)
    {
        // Each bucket snapshot is immutable and no map-wide lock spans candidate scanning.
        return this._map.GetInRange(point, range);
    }

    /// <summary>Gets matching objects in range without holding the map topology lock.</summary>
    /// <typeparam name="T">The requested object type.</typeparam>
    /// <param name="point">The search center.</param>
    /// <param name="range">The maximum range.</param>
    /// <param name="filter">An optional additional predicate.</param>
    /// <returns>The matching objects in range.</returns>
    internal List<T> GetInRange<T>(Point point, int range, Predicate<T>? filter = null)
        where T : class, ILocateable
    {
        // Each bucket snapshot is immutable and no map-wide lock spans candidate scanning.
        return this._map.GetInRange(point, range, filter);
    }

    /// <summary>Gets the backing capacity of the watcher set for the bucket containing <paramref name="point"/>.</summary>
    /// <param name="point">The map coordinate.</param>
    /// <returns>The watcher set capacity, or 0 if no observers watch that bucket.</returns>
    internal int GetWatcherCapacity(Point point)
    {
        lock (this.Gate)
        {
            return this._watchers.TryGetValue(this._map[point], out var watchers) ? watchers.Capacity : 0;
        }
    }

    /// <summary>Moves the object only if a previously scheduled movement is still valid.</summary>
    /// <param name="obj">The moving object.</param>
    /// <param name="target">The new coordinate.</param>
    /// <param name="moveLock">The object movement guard.</param>
    /// <param name="moveType">The movement kind.</param>
    /// <param name="token">Movement lifetime.</param>
    /// <param name="expectedEpoch">The optional scheduling generation.</param>
    /// <returns>Ordered movement and visibility notifications.</returns>
    internal async ValueTask MoveIfCurrentAsync(
        ILocateable obj,
        Point target,
        AsyncLock moveLock,
        MoveType moveType,
        CancellationToken token,
        int? expectedEpoch)
    {
        Change change;
        using (await moveLock.LockAsync().ConfigureAwait(false))
        {
            lock (this.Gate)
            {
                if (token.IsCancellationRequested || (obj is Monster m && (!m.IsAlive || m.IsDisposed || m.IsDisposing
                    || (expectedEpoch is { } epoch && m.MovementEpoch != epoch))))
                {
                    return;
                }

                change = this.Commit(obj, target, moveType, false);
            }
        }

        await change.PublishAsync(obj).ConfigureAwait(false);
        if (change.Present && obj is IObservable observable)
        {
            await ScopeMovement.SendAsync(observable, obj, moveType, change.TeleportArrivals).ConfigureAwait(false);
        }
    }

    /// <summary>Finds the nearest matching object without holding the map topology lock.</summary>
    /// <typeparam name="T">The requested object type.</typeparam>
    /// <param name="p">Search center.</param>
    /// <param name="range">Search distance.</param>
    /// <param name="eligible">The current eligibility predicate.</param>
    /// <returns>A matching spatial snapshot entry, if any.</returns>
    internal T? FindNearest<T>(Point p, int range, Predicate<T> eligible)
        where T : class, ILocateable
    {
        // Advisory only: membership and eligibility are checked again at action time.
        // Each bucket snapshot is immutable and no map-wide lock spans candidate scanning.
        return this._map.FindNearest(p, range, eligible);
    }

    /// <summary>Commits spatial and subscription changes under the shared map topology lock.</summary>
    /// <param name="obj">The affected object.</param>
    /// <param name="target">The new position.</param>
    /// <param name="move">The movement kind, if moving.</param>
    /// <param name="remove">Whether to remove membership.</param>
    /// <returns>A change to publish outside the lock, including partial work if registration fails.</returns>
    internal Change Commit(ILocateable obj, Point target, MoveType? move, bool remove)
    {
        AoiDelivery? batch = null;
        try
        {
            return this.CommitCore(obj, target, move, remove, ref batch);
        }
        catch (Exception ex)
        {
            // The caller will start already queued recipients after releasing the topology lock.
            return new(batch, null, null, false, false, Failure: ExceptionDispatchInfo.Capture(ex));
        }
    }

    private Change CommitCore(ILocateable obj, Point target, MoveType? move, bool remove, ref AoiDelivery? batch)
    {
        this._members.TryGetValue(obj, out var previous);
        if (previous is null && (remove || move.HasValue))
        {
            return default; // a delayed walker cannot reinsert an already removed NPC
        }

        if (move == MoveType.Walk && obj is ISupportWalk walking && walking.WalkTarget != target)
        {
            return default; // a newer walk or teleport superseded this request while waiting
        }

        if (move.HasValue && obj is IBucketMapObserver moving && ScopeMailbox.TryGet(moving, out var owner)
            && !owner!.Owns(this))
        {
            return default;
        }

        var next = remove ? null : this._map[target];
        bool notifyPosition = false;
        if (move.HasValue && move != MoveType.Walk)
        {
            switch (obj)
            {
                case Player player: notifyPosition = player.SetMapPosition(target); break;
                case AttackableNpcBase npc: notifyPosition = npc.SetMapPosition(target); break;
                default: obj.Position = target; break;
            }
        }

        if (ReferenceEquals(previous, next))
        {
            if (!remove && obj is IBucketMapObserver sameBucketViewer)
            {
                this.RefreshSameBucketSubscriptions(sameBucketViewer, target, ref batch);
            }

            return new(batch, null, null, next is not null, notifyPosition);
        }

        bool resetPrior = this.RecordBucket(obj, previous, next);
        previous?.Erase(obj);
        next?.Insert(obj);
        if (next is null)
        {
            this._members.Remove(obj);
        }
        else
        {
            this._members[obj] = next;
        }

        this.BuildVisibilityChanges(obj, previous, next, move, ref batch, out var teleportArrivals);

        if (obj is IBucketMapObserver viewer)
        {
            var subscriptions = remove ? [] : this._map.GetBucketsInRange(target, viewer.InfoRange).ToArray();
            this.UpdateSubscriptions(viewer, subscriptions, previous is null, resetPrior, ref batch);
        }

        return new(batch, previous, next, next is not null, notifyPosition, teleportArrivals);
    }

    private void RefreshSameBucketSubscriptions(IBucketMapObserver viewer, Point target, ref AoiDelivery? batch)
    {
        var prior = this._watched.GetValueOrDefault(viewer);
        int range = viewer.InfoRange;
        if (prior is not null && this._map.MatchesBucketsInRange(target, range, prior))
        {
            return;
        }

        var subscriptions = this._map.GetBucketsInRange(target, range).ToArray();
        this.UpdateSubscriptions(viewer, subscriptions, initial: false, resetPrior: false, ref batch);
    }

    private bool RecordBucket(ILocateable obj, Bucket<ILocateable>? previous, Bucket<ILocateable>? next)
    {
        if (obj is not IHasBucketInformation info)
        {
            return false;
        }

        if (obj is not IBucketMapObserver viewer || !ScopeMailbox.TryGet(viewer, out var mailbox))
        {
            info.OldBucket = previous;
            info.NewBucket = next;
            return false;
        }

        lock (viewer.ObservingBuckets)
        {
            bool resetPrior = previous is null && mailbox!.Bind(this);
            if (!mailbox!.Owns(this))
            {
                return false;
            }

            info.OldBucket = previous;
            info.NewBucket = next;
            if (next is null)
            {
                mailbox.Unbind(this);
            }

            return resetPrior;
        }
    }

    private ValueTask ApplyAsync(ILocateable obj, Point target, MoveType? move, bool remove)
    {
        Change change;
        lock (this.Gate)
        {
            change = this.Commit(obj, target, move, remove);
        }

        return change.PublishAsync(obj);
    }

    private void UpdateSubscriptions(
        IBucketMapObserver viewer,
        Bucket<ILocateable>[] next,
        bool initial,
        bool resetPrior,
        ref AoiDelivery? batch)
    {
        var prior = this._watched.GetValueOrDefault(viewer) ?? [];
        var watching = viewer.ObservingBuckets;
        ScopeBucketItems departures = default;
        ScopeBucketItems arrivals = default;
        lock (watching)
        {
            bool current = !ScopeMailbox.TryGet(viewer, out var binding) || binding!.Owns(this);
            if (initial && current)
            {
                watching.Clear();
            }

            this.LeaveBuckets(viewer, prior, next, ref departures);
            this.EnterBuckets(viewer, prior, next, current, ref arrivals);
        }

        if (next.Length == 0)
        {
            this._watched.Remove(viewer);
        }
        else
        {
            this._watched[viewer] = next;
        }

        var exclude = initial ? null : viewer as ILocateable;
        var left = departures.Finish(exclude);
        var entered = arrivals.Finish(exclude);
        if (!resetPrior && left.Count == 0 && entered.Count == 0)
        {
            return;
        }

        batch ??= new();
        if (ScopeMailbox.TryGet(viewer, out var mailbox))
        {
            var map = (viewer as ILocateable)?.CurrentMap;
            var notice = new ScopeNotice(
                left,
                entered,
                map,
                Silent: next.Length == 0,
                ResetPrior: resetPrior,
                Origin: this);
            mailbox!.Post(batch, notice);
            return;
        }

        // Existing observers keep the original API and leave-before-enter callback order.
        if (left is { Count: > 0 })
        {
            batch.Post(viewer, AoiDelivery.Kind.Left, group: [.. left]);
        }

        if (entered is { Count: > 0 })
        {
            batch.Post(viewer, AoiDelivery.Kind.Entered, group: [.. entered]);
        }
    }

    private void LeaveBuckets(
        IBucketMapObserver viewer,
        Bucket<ILocateable>[] prior,
        Bucket<ILocateable>[] next,
        ref ScopeBucketItems departures)
    {
        for (int i = prior.Length - 1; i >= 0; i--)
        {
            var bucket = prior[i];
            if (Array.IndexOf(next, bucket) >= 0)
            {
                continue;
            }

            viewer.ObservingBuckets.Remove(bucket);
            if (this._watchers.TryGetValue(bucket, out var watchers) && watchers.Remove(viewer))
            {
                this.UpdateWatcherBucketAfterRemoval(bucket, watchers);
            }

            departures.Add(bucket.Snapshot());
        }
    }

    private void EnterBuckets(
        IBucketMapObserver viewer,
        Bucket<ILocateable>[] prior,
        Bucket<ILocateable>[] next,
        bool current,
        ref ScopeBucketItems arrivals)
    {
        foreach (var bucket in next)
        {
            if (Array.IndexOf(prior, bucket) >= 0)
            {
                continue;
            }

            if (current)
            {
                viewer.ObservingBuckets.Add(bucket);
            }

            if (!this._watchers.TryGetValue(bucket, out var watchers))
            {
                this._watchers.Add(bucket, watchers = this.RentWatcherSet());
            }

            watchers.Add(viewer);
            arrivals.Add(bucket.Snapshot());
        }
    }

    private HashSet<IBucketMapObserver> RentWatcherSet() =>
        this._watcherPool.Count > 0
            ? this._watcherPool.Pop()
            : new(ReferenceEqualityComparer.Instance);

    private void UpdateWatcherBucketAfterRemoval(
        Bucket<ILocateable> bucket,
        HashSet<IBucketMapObserver> watchers)
    {
        if (watchers.Count == 0)
        {
            this._watchers.Remove(bucket);
            this.ReleaseWatcherSet(watchers);
            return;
        }

        if (watchers.Capacity >= HotspotTrimMinCapacity
            && watchers.Count <= watchers.Capacity / HotspotTrimShrinkDivisor)
        {
            watchers.TrimExcess(Math.Max(PooledWatcherTrimCapacity, watchers.Count * 2));
        }
    }

    private void ReleaseWatcherSet(HashSet<IBucketMapObserver> watchers)
    {
        watchers.Clear();
        if (this._watcherPool.Count >= WatcherPoolCapacity)
        {
            return;
        }

        if (watchers.Capacity > PooledWatcherMaxCapacity)
        {
            watchers.TrimExcess(PooledWatcherTrimCapacity);
        }

        this._watcherPool.Push(watchers);
    }

    private void BuildVisibilityChanges(
        ILocateable obj,
        Bucket<ILocateable>? previous,
        Bucket<ILocateable>? next,
        MoveType? move,
        ref AoiDelivery? batch,
        out HashSet<IWorldObserver>? teleportArrivals)
    {
        teleportArrivals = null;
        var oldViews = previous is null ? null : this._watchers.GetValueOrDefault(previous);
        var newViews = next is null ? null : this._watchers.GetValueOrDefault(next);
        if (oldViews is not null)
        {
            foreach (var view in oldViews)
            {
                if (!(newViews?.Contains(view) ?? false))
                {
                    this.PostMovement(ref batch, view, obj, false);
                }
            }
        }

        if (newViews is not null)
        {
            foreach (var view in newViews)
            {
                if (oldViews?.Contains(view) == true)
                {
                    continue;
                }

                this.PostMovement(ref batch, view, obj, true);
                if (move == MoveType.Teleport && view is IWorldObserver observer)
                {
                    (teleportArrivals ??= new(ReferenceEqualityComparer.Instance)).Add(observer);
                }
            }
        }
    }

    private void PostMovement(ref AoiDelivery? batch, IBucketMapObserver viewer, ILocateable obj, bool added)
    {
        batch ??= new();
        if (!ScopeMailbox.TryGet(viewer, out var mailbox))
        {
            batch.Post(viewer, added ? AoiDelivery.Kind.Added : AoiDelivery.Kind.Removed, obj);
            return;
        }

        var items = ScopeSingleton<ILocateable>.Of(obj);
        var map = (viewer as ILocateable)?.CurrentMap;
        var notice = added
            ? new ScopeNotice([], items, map, Fresh: true, Origin: this)
            : new ScopeNotice(items, [], map, Origin: this);
        mailbox!.Post(batch, notice);
    }

    /// <summary>An ordered visibility publication, possibly containing a partially committed failure.</summary>
    /// <param name="Batch">The notification batch.</param>
    /// <param name="Old">The source bucket.</param>
    /// <param name="Next">The destination bucket.</param>
    /// <param name="Present">Whether the object remains present.</param>
    /// <param name="NotifyPosition">Whether to publish a position event.</param>
    /// <param name="TeleportArrivals">Observers newly reached by a teleport.</param>
    /// <param name="Failure">An exception encountered while preparing the change.</param>
    internal readonly record struct Change(
        AoiDelivery? Batch,
        Bucket<ILocateable>? Old,
        Bucket<ILocateable>? Next,
        bool Present,
        bool NotifyPosition,
        HashSet<IWorldObserver>? TeleportArrivals = null,
        ExceptionDispatchInfo? Failure = null)
    {
        /// <summary>Starts both receipts without orphaning the second if the first throws.</summary>
        /// <param name="leave">The committed departure.</param>
        /// <param name="enter">The committed arrival.</param>
        /// <param name="obj">The affected object.</param>
        /// <returns>The ordered publication of both changes.</returns>
        internal static async ValueTask PublishPairAsync(Change leave, Change enter, ILocateable obj)
        {
            var earlier = leave.PublishAsync(obj);

            // Both stages were committed in one lock. Do not strand the second FIFO on a failed first callback.
            enter.Batch?.Start();
            try
            {
                await earlier.ConfigureAwait(false);
            }
            catch (Exception first)
            {
                try
                {
                    await enter.PublishAsync(obj).ConfigureAwait(false);
                }
                catch (Exception second)
                {
                    throw new AggregateException(first, second);
                }

                throw;
            }

            await enter.PublishAsync(obj).ConfigureAwait(false);
        }

        /// <summary>Drains committed recipients and then emits bucket and position events.</summary>
        /// <param name="obj">The affected object.</param>
        /// <returns>The complete notification receipt.</returns>
        internal async ValueTask PublishAsync(ILocateable obj)
        {
            if (this.Failure is { } failure)
            {
                if (this.Batch is { } partial)
                {
                    try
                    {
                        await partial.FlushAsync().ConfigureAwait(false);
                    }
                    catch (Exception callback)
                    {
                        throw new AggregateException(failure.SourceException, callback);
                    }
                }

                failure.Throw();
            }

            if (this.Batch is not null)
            {
                await this.Batch.FlushAsync().ConfigureAwait(false);
            }

            if (this.NotifyPosition)
            {
                if (obj is Player player)
                {
                    player.NotifyMapPosition();
                }
                else if (obj is AttackableNpcBase npc)
                {
                    npc.NotifyMapPosition();
                }
            }

            if (this.Old is not null)
            {
                await this.Old.NotifyAsync(obj, false).ConfigureAwait(false);
            }

            if (this.Next is not null)
            {
                await this.Next.NotifyAsync(obj, true).ConfigureAwait(false);
            }
        }
    }
}
