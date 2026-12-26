// <copyright file="BucketAreaOfInterestWatcherPoolTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;

/// <summary>Regression tests for watcher dictionary comparer, watcher set pooling, and hotspot trimming.</summary>
[TestFixture]
public sealed class BucketAreaOfInterestWatcherPoolTests
{
    /// <summary>Verifies that the internal watcher bucket dictionary uses reference equality.</summary>
    [Test]
    public void WatchersDictionaryUsesReferenceEqualityComparer()
    {
        var manager = new BucketAreaOfInterestManager(8);
        Assert.That(manager.WatchersComparer, Is.SameAs(ReferenceEqualityComparer.Instance));
    }

    /// <summary>Verifies repeated 0-to-1 boundary oscillation reuses pooled sets without leaking stale observers.</summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task BoundaryOscillationReusesWatcherSetsWithoutStaleObserversAsync()
    {
        var manager = new BucketAreaOfInterestManager(8);
        var observerA = new TrackingObserver(new(31, 32), 8);
        var markerLeft = new TrackingLocateable(new(20, 32));
        var markerRight = new TrackingLocateable(new(44, 32));

        await manager.AddObjectAsync(markerLeft).ConfigureAwait(false);
        await manager.AddObjectAsync(markerRight).ConfigureAwait(false);
        await manager.AddObjectAsync(observerA).ConfigureAwait(false);

        Assert.That(observerA.Visible, Does.Contain(markerLeft));
        Assert.That(observerA.Visible, Does.Not.Contain(markerRight));

        for (int step = 0; step < 200; step++)
        {
            var target = (step & 1) == 0 ? new Point(32, 32) : new Point(31, 32);
            await manager.MoveObjectAsync(observerA, target, observerA.MoveLock, MoveType.Instant)
                .ConfigureAwait(false);

            bool expectRight = (step & 1) == 0;
            Assert.That(observerA.Visible.Contains(markerRight), Is.EqualTo(expectRight));
            Assert.That(observerA.Visible.Contains(markerLeft), Is.EqualTo(!expectRight));
        }

        await manager.RemoveObjectAsync(observerA).ConfigureAwait(false);
        int pooledAfterRemove = manager.WatcherPoolCount;
        Assert.That(pooledAfterRemove, Is.GreaterThan(0));
        Assert.That(pooledAfterRemove, Is.LessThanOrEqualTo(64));

        // Reuse pooled sets for a brand new observer and verify the removed observer receives no stale events.
        int priorEventsForA = observerA.EventCount;
        var observerB = new TrackingObserver(new(120, 120), 8);
        var markerFar = new TrackingLocateable(new(120, 120));
        await manager.AddObjectAsync(observerB).ConfigureAwait(false);
        Assert.That(manager.WatcherPoolCount, Is.LessThan(pooledAfterRemove));

        await manager.AddObjectAsync(markerFar).ConfigureAwait(false);
        Assert.That(observerB.Visible, Does.Contain(markerFar));
        Assert.That(observerA.EventCount, Is.EqualTo(priorEventsForA));
    }

    /// <summary>Verifies that draining a 500-watcher hotspot to 1 trims capacity while preserving notifications.</summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task HotspotDrainFrom500To1TrimsCapacityAndPreservesDeliveryAsync()
    {
        var manager = new BucketAreaOfInterestManager(8);
        var hotspot = new Point(64, 64);
        var observers = new TrackingObserver[500];

        for (int i = 0; i < observers.Length; i++)
        {
            observers[i] = new TrackingObserver(hotspot, 8);
            await manager.AddObjectAsync(observers[i]).ConfigureAwait(false);
        }

        int peakCapacity = manager.GetWatcherCapacity(hotspot);
        Assert.That(peakCapacity, Is.GreaterThanOrEqualTo(500));

        for (int i = 1; i < observers.Length; i++)
        {
            await manager.RemoveObjectAsync(observers[i]).ConfigureAwait(false);
        }

        int drainedCapacity = manager.GetWatcherCapacity(hotspot);
        Assert.That(drainedCapacity, Is.GreaterThan(0));
        Assert.That(drainedCapacity, Is.LessThanOrEqualTo(64));

        int removedObserverEvents = observers[1].EventCount;
        var probe = new TrackingLocateable(hotspot);
        await manager.AddObjectAsync(probe).ConfigureAwait(false);
        Assert.That(observers[0].Visible, Does.Contain(probe));
        Assert.That(observers[1].EventCount, Is.EqualTo(removedObserverEvents));

        await manager.RemoveObjectAsync(probe).ConfigureAwait(false);
        Assert.That(observers[0].Visible, Does.Not.Contain(probe));

        // Drain to 0 and re-enter to verify pooled set capacity is trimmed to small size.
        await manager.RemoveObjectAsync(observers[0]).ConfigureAwait(false);
        Assert.That(manager.GetWatcherCapacity(hotspot), Is.EqualTo(0));
        Assert.That(manager.WatcherPoolCount, Is.GreaterThan(0));

        var fresh = new TrackingObserver(hotspot, 8);
        await manager.AddObjectAsync(fresh).ConfigureAwait(false);
        Assert.That(manager.GetWatcherCapacity(hotspot), Is.LessThanOrEqualTo(7));
    }

    /// <summary>Verifies fixed-seed random movements match an independent bucket-membership oracle at every step.</summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task FixedSeedOracleReplayMatchesReferenceVisibilityAsync()
    {
        const int chunkSize = 8;
        const int infoRange = 8;
        var rng = new Random(20260405);
        var manager = new BucketAreaOfInterestManager(chunkSize);
        var observers = new TrackingObserver[16];
        var targets = new TrackingLocateable[32];

        for (int i = 0; i < observers.Length; i++)
        {
            observers[i] = new TrackingObserver(RandomPoint(rng, 40, 88), infoRange);
            await manager.AddObjectAsync(observers[i]).ConfigureAwait(false);
        }

        for (int i = 0; i < targets.Length; i++)
        {
            targets[i] = new TrackingLocateable(RandomPoint(rng, 40, 88));
            await manager.AddObjectAsync(targets[i]).ConfigureAwait(false);
        }

        AssertOracleMatches(observers, targets);

        for (int step = 0; step < 250; step++)
        {
            if (rng.Next(2) == 0)
            {
                var obs = observers[rng.Next(observers.Length)];
                await manager.MoveObjectAsync(obs, RandomPoint(rng, 40, 88), obs.MoveLock, MoveType.Instant)
                    .ConfigureAwait(false);
            }
            else
            {
                var item = targets[rng.Next(targets.Length)];
                await manager.MoveObjectAsync(item, RandomPoint(rng, 40, 88), item.MoveLock, MoveType.Instant)
                    .ConfigureAwait(false);
            }

            AssertOracleMatches(observers, targets);
        }
    }

    private static Point RandomPoint(Random rng, int min, int max) =>
        new((byte)rng.Next(min, max), (byte)rng.Next(min, max));

    private static void AssertOracleMatches(TrackingObserver[] observers, TrackingLocateable[] targets)
    {
        foreach (var obs in observers)
        {
            var expected = new HashSet<ILocateable>(ReferenceEqualityComparer.Instance);
            foreach (var bucket in obs.ObservingBuckets)
            {
                foreach (var item in bucket)
                {
                    if (!ReferenceEquals(item, obs))
                    {
                        expected.Add(item);
                    }
                }
            }

            foreach (var other in observers)
            {
                if (ReferenceEquals(other, obs))
                {
                    continue;
                }

                Assert.That(obs.Visible.Contains(other), Is.EqualTo(expected.Contains(other)));
            }

            foreach (var target in targets)
            {
                Assert.That(obs.Visible.Contains(target), Is.EqualTo(expected.Contains(target)));
            }
        }
    }

    private class TrackingLocateable(Point position) : ILocateable
    {
        public ushort Id { get; set; }

        public GameMap CurrentMap => null!;

        public Point Position { get; set; } = position;

        public AsyncLock MoveLock { get; } = new();
    }

    private sealed class TrackingObserver(Point position, int infoRange)
        : TrackingLocateable(position), IBucketMapObserver
    {
        public int InfoRange { get; } = infoRange;

        public IList<Bucket<ILocateable>> ObservingBuckets { get; } = new List<Bucket<ILocateable>>();

        public HashSet<ILocateable> Visible { get; } = new(ReferenceEqualityComparer.Instance);

        public int EventCount { get; private set; }

        public ValueTask LocateableAddedAsync(ILocateable item)
        {
            this.EventCount++;
            this.Visible.Add(item);
            return ValueTask.CompletedTask;
        }

        public ValueTask LocateableRemovedAsync(ILocateable item)
        {
            this.EventCount++;
            this.Visible.Remove(item);
            return ValueTask.CompletedTask;
        }

        public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> items)
        {
            this.EventCount++;
            foreach (var item in items)
            {
                this.Visible.Add(item);
            }

            return ValueTask.CompletedTask;
        }

        public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> items)
        {
            this.EventCount++;
            foreach (var item in items)
            {
                this.Visible.Remove(item);
            }

            return ValueTask.CompletedTask;
        }
    }
}
