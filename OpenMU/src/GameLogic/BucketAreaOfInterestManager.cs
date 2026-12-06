// <copyright file="BucketAreaOfInterestManager.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 原子更新地图桶成员并收集观察者变更。
// Commit、Apply
// GameMap 持拓扑锁；AoiDelivery 在锁外发送。
// 陈旧行走不能恢复已移除对象或覆盖新的目的地。

namespace MUnique.OpenMU.GameLogic;

using System.Threading;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;

/// <summary>Atomic spatial transitions with immutable, ordered notifications outside the topology lock.</summary>
internal sealed class BucketAreaOfInterestManager : IAreaOfInterestManager
{
    private readonly BucketMap<ILocateable> _map;
    private readonly Dictionary<ILocateable, Bucket<ILocateable>> _members = new(ReferenceEqualityComparer.Instance);
    private readonly Dictionary<Bucket<ILocateable>, HashSet<IBucketMapObserver>> _watchers = new();

    internal BucketAreaOfInterestManager(int chunkSize) =>
        this._map = new(0x100, true, chunkSize / 2, chunkSize);

    internal object Gate { get; } = new();

    /// <inheritdoc/>
    public ValueTask AddObjectAsync(ILocateable obj) => this.Apply(obj, obj.Position, null, remove: false);

    /// <inheritdoc/>
    public ValueTask RemoveObjectAsync(ILocateable obj) => this.Apply(obj, default, null, remove: true);

    /// <inheritdoc/>
    public ValueTask MoveObjectAsync(ILocateable obj, Point target, AsyncLock moveLock, MoveType moveType) =>
        this.MoveIfCurrentAsync(obj, target, moveLock, moveType, default, null);

    internal async ValueTask MoveIfCurrentAsync(ILocateable obj, Point target, AsyncLock moveLock, MoveType moveType,
        CancellationToken token, int? expectedEpoch)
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

    /// <inheritdoc/>
    public IEnumerable<ILocateable> GetInRange(Point point, int range)
    {
        lock (this.Gate)
        {
            return this._map.GetInRange(point, range);
        }
    }

    internal T? FindNearest<T>(Point p, int range, Predicate<T> eligible)
        where T : class, ILocateable
    {
        // Advisory only: membership and eligibility are checked again at action time.
        // Each bucket snapshot is immutable and no map-wide lock spans candidate scanning.
        return this._map.FindNearest(p, range, eligible);
    }

    // Called with Gate held; GameMap commits id membership in the same transaction.
    internal Change Commit(ILocateable obj, Point target, MoveType? move, bool remove)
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
            return new(null, null, null, next is not null, notifyPosition);
        }

        if (obj is IHasBucketInformation info)
        {
            info.OldBucket = previous;
            info.NewBucket = next;
        }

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

        var batch = this.BuildVisibilityChanges(obj, previous, next, move, out var teleportArrivals);

        if (obj is IBucketMapObserver viewer)
        {
            this.UpdateSubscriptions(viewer, remove ? [] : this._map.GetBucketsInRange(target, viewer.InfoRange)
                .ToArray(), previous is null, ref batch);
        }

        return new(batch, previous, next, next is not null, notifyPosition, teleportArrivals);
    }

    private ValueTask Apply(ILocateable obj, Point target, MoveType? move, bool remove)
    {
        Change change;
        lock (this.Gate)
        {
            change = this.Commit(obj, target, move, remove);
        }

        return change.PublishAsync(obj);
    }

    private void UpdateSubscriptions(IBucketMapObserver viewer, Bucket<ILocateable>[] next, bool initial,
        ref AoiDelivery? batch)
    {
        var watching = viewer.ObservingBuckets;
        List<ILocateable>? left = null, entered = null;
        lock (watching)
        {
            for (int i = watching.Count - 1; i >= 0; i--)
            {
                var bucket = watching[i];
                if (Array.IndexOf(next, bucket) >= 0)
                {
                    continue;
                }

                watching.RemoveAt(i);
                if (this._watchers.TryGetValue(bucket, out var observers) && observers.Remove(viewer)
                    && observers.Count == 0)
                {
                    this._watchers.Remove(bucket);
                }

                if (bucket.Count != 0)
                {
                    (left ??= []).AddRange(bucket.Snapshot());
                }
            }

            foreach (var bucket in next)
            {
                if (watching.Contains(bucket))
                {
                    continue;
                }

                watching.Add(bucket);
                if (!this._watchers.TryGetValue(bucket, out var observers))
                {
                    this._watchers.Add(bucket, observers = new(ReferenceEqualityComparer.Instance));
                }

                observers.Add(viewer);
                if (bucket.Count != 0)
                {
                    (entered ??= []).AddRange(bucket.Snapshot());
                }
            }
        }

        if (viewer is ILocateable self && !initial)
        {
            left?.Remove(self);
            entered?.Remove(self);
        }

        if (left is not { Count: > 0 } && entered is not { Count: > 0 })
        {
            return;
        }

        batch ??= new();
        if (ScopeMailbox.TryGet(viewer, out var mailbox))
        {
            var map = (viewer as ILocateable)?.CurrentMap;
            mailbox!.Post(batch, new(left ?? [], entered ?? [], map, Silent: next.Length == 0));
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

    internal readonly record struct Change(AoiDelivery? Batch, Bucket<ILocateable>? Old, Bucket<ILocateable>? Next,
        bool Present, bool NotifyPosition, HashSet<IWorldObserver>? TeleportArrivals = null)
    {
        internal async ValueTask PublishAsync(ILocateable obj)
        {
            if (this.Batch is not null)
            {
                await this.Batch.FlushAsync().ConfigureAwait(false);
            }

            if (this.NotifyPosition)
            {
                if (obj is Player player) { player.NotifyMapPosition(); }
                else if (obj is AttackableNpcBase npc) { npc.NotifyMapPosition(); }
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

    private AoiDelivery? BuildVisibilityChanges(
        ILocateable obj, Bucket<ILocateable>? previous, Bucket<ILocateable>? next, MoveType? move,
        out HashSet<IWorldObserver>? teleportArrivals)
    {
        teleportArrivals = null;
        AoiDelivery? batch = null;
        var oldViews = previous is null ? null : this._watchers.GetValueOrDefault(previous);
        var newViews = next is null ? null : this._watchers.GetValueOrDefault(next);
        if (oldViews is not null)
        {
            foreach (var view in oldViews)
            {
                if (!(newViews?.Contains(view) ?? false))
                {
                    PostMovement(ref batch, view, obj, false);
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

                PostMovement(ref batch, view, obj, true);
                if (move == MoveType.Teleport && view is IWorldObserver observer)
                {
                    (teleportArrivals ??= new(ReferenceEqualityComparer.Instance)).Add(observer);
                }
            }
        }

        return batch;
    }

    private static void PostMovement(ref AoiDelivery? batch, IBucketMapObserver viewer, ILocateable obj, bool added)
    {
        batch ??= new();
        if (!ScopeMailbox.TryGet(viewer, out var mailbox))
        {
            batch.Post(viewer, added ? AoiDelivery.Kind.Added : AoiDelivery.Kind.Removed, obj);
            return;
        }

        var items = ScopeSingleton<ILocateable>.Of(obj);
        var map = (viewer as ILocateable)?.CurrentMap;
        var notice = added ? new ScopeNotice([], items, map, Fresh: true) : new ScopeNotice(items, [], map);
        mailbox!.Post(batch, notice);
    }
}
