// <copyright file="BucketBoundsAoiTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Diagnostics.Tracing;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;

/// <summary>Verifies BucketBounds equivalence, ObservedBucketList swap-remove, zero-alloc diff, and AOI oracle parity.</summary>
[TestFixture]
public sealed class BucketBoundsAoiTests
{
    /// <summary>Verifies <see cref="BucketBounds"/> empty, contains, and intersection semantics.</summary>
    [Test]
    public void BucketBoundsOperationsHandleEmptyAndOverlaps()
    {
        Assert.That(BucketBounds.Empty.IsEmpty, Is.True);
        Assert.That(BucketBounds.Empty.Contains(0, 0), Is.False);
        Assert.That(BucketBounds.Empty.Intersects(new BucketBounds(0, 1, 0, 1)), Is.False);

        var rect = new BucketBounds(2, 4, 3, 5);
        Assert.That(rect.IsEmpty, Is.False);
        Assert.That(rect.Contains(2, 3), Is.True);
        Assert.That(rect.Contains(4, 5), Is.True);
        Assert.That(rect.Contains(1, 3), Is.False);
        Assert.That(rect.Contains(4, 6), Is.False);
        Assert.That(rect.Intersects(new BucketBounds(4, 6, 5, 7)), Is.True);
        Assert.That(rect.Intersects(new BucketBounds(5, 6, 3, 5)), Is.False);
    }

    /// <summary>Verifies <see cref="BucketMap{T}.GetBucketBounds"/> matches <see cref="BucketMap{T}.GetBucketsInRange"/> for all coordinates and borders.</summary>
    [Test]
    public void GetBucketBoundsMatchesGetBucketsInRangeForAllCoordinatesAndBorders()
    {
        var map8 = new BucketMap<int>(0x100, true, 1, 8);
        foreach (int range in new[] { 0, 8, 16 })
        {
            for (int x = 0; x <= 255; x++)
            {
                for (int y = 0; y <= 255; y++)
                {
                    AssertBoundsMatchRange(map8, new Point((byte)x, (byte)y), range);
                }
            }
        }

        Point[] corners =
        [
            new(0, 0), new(255, 255), new(0, 255), new(255, 0),
            new(0, 128), new(255, 128), new(128, 0), new(128, 255), new(127, 128),
        ];
        foreach (int chunkSize in new[] { 4, 8, 16 })
        {
            var map = new BucketMap<int>(0x100, true, 1, chunkSize);
            foreach (int range in new[] { 0, 1, 4, 8, 12, 16, 20, 32, 255 })
            {
                foreach (var point in corners)
                {
                    AssertBoundsMatchRange(map, point, range);
                }
            }
        }
    }

    /// <summary>Verifies <see cref="ObservedBucketList"/> swap-remove and concurrent snapshot enumeration.</summary>
    /// <returns>The asynchronous verification task.</returns>
    [Test]
    public async Task ObservedBucketListSwapRemoveAndConcurrentSnapshotAsync()
    {
        var list = new ObservedBucketList();
        var buckets = Enumerable.Range(0, 6).Select(_ => new Bucket<ILocateable>(4)).ToArray();

        lock (list)
        {
            foreach (var bucket in buckets)
            {
                list.AddUnlocked(bucket);
            }

            Assert.That(list.RemoveUnlocked(buckets[0]), Is.True);
            Assert.That(list.RemoveUnlocked(buckets[3]), Is.True);
            Assert.That(list.RemoveUnlocked(buckets[5]), Is.True);
            Assert.That(list.RemoveUnlocked(buckets[0]), Is.False);
        }

        Assert.That(list.Count, Is.EqualTo(3));
        Assert.That(list.ToArray(), Is.EquivalentTo(new[] { buckets[1], buckets[2], buckets[4] }));

        lock (list)
        {
            list.ClearUnlocked();
        }

        Assert.That(list.Count, Is.EqualTo(0));

        // Verify public IList contract and concurrent snapshot enumeration.
        list.Add(buckets[0]);
        list.Insert(0, buckets[1]);
        Assert.That(list.IndexOf(buckets[1]), Is.EqualTo(0));
        Assert.That(list.Contains(buckets[0]), Is.True);
        var copy = new Bucket<ILocateable>[2];
        list.CopyTo(copy, 0);
        Assert.That(copy, Is.EqualTo(new[] { buckets[1], buckets[0] }));
        Assert.That(list.Remove(buckets[1]), Is.True);
        list.RemoveAt(0);
        Assert.That(list.Count, Is.EqualTo(0));

        using var cts = new System.Threading.CancellationTokenSource();
        var writer = Task.Run(() =>
        {
            for (int i = 0; i < 4000; i++)
            {
                var bucket = buckets[i % buckets.Length];
                lock (list)
                {
                    if ((i & 1) == 0)
                    {
                        list.AddUnlocked(bucket);
                    }
                    else
                    {
                        list.RemoveUnlocked(bucket);
                    }
                }
            }

            cts.Cancel();
        });

        int snapshots = 0;
        while (!cts.IsCancellationRequested)
        {
            foreach (var bucket in list)
            {
                Assert.That(bucket, Is.Not.Null);
            }

            snapshots++;
        }

        await writer.ConfigureAwait(false);
        Assert.That(snapshots, Is.GreaterThan(0));
    }

    /// <summary>Verifies leave-before-enter ordering and zero Bucket[] allocations during observer ping-pong.</summary>
    /// <returns>The asynchronous verification task.</returns>
    [Test]
    public async Task CrossBucketMovePreservesLeaveBeforeEnterAndZeroBucketArrayAllocationsAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), 8);
        var observer = new OracleObserver(1, map, new Point(15, 40), 8);
        var westItem = new PassiveLocateable(2, map, new Point(0, 40));
        var eastItem = new PassiveLocateable(3, map, new Point(24, 40));

        await map.AddAsync(westItem).ConfigureAwait(false);
        await map.AddAsync(eastItem).ConfigureAwait(false);
        await map.AddAsync(observer).ConfigureAwait(false);

        observer.Events.Clear();
        await map.MoveAsync(observer, new Point(16, 40), observer.MoveLock, MoveType.Instant).ConfigureAwait(false);
        Assert.That(observer.Events, Is.EqualTo(new[] { "Left", "Entered" }));
        Assert.That(observer.Visible.Contains(westItem), Is.False);
        Assert.That(observer.Visible.Contains(eastItem), Is.True);

        // Warm up, then verify zero Bucket<ILocateable>[] allocations across 200 boundary ping-pong moves.
        for (int i = 0; i < 10; i++)
        {
            byte x = (byte)((i & 1) == 0 ? 15 : 16);
            await map.MoveAsync(observer, new Point(x, 40), observer.MoveLock, MoveType.Instant).ConfigureAwait(false);
        }

        using var listener = new BucketArrayAllocationListener();
        for (int i = 0; i < 200; i++)
        {
            byte x = (byte)((i & 1) == 0 ? 15 : 16);
            await map.MoveAsync(observer, new Point(x, 40), observer.MoveLock, MoveType.Instant).ConfigureAwait(false);
        }

        Assert.That(listener.BucketArrayAllocations, Is.EqualTo(0));
    }

    /// <summary>Verifies zero visibility mismatches against a fixed-seed AOI oracle across moves, ping-pong, and map transitions.</summary>
    /// <returns>The asynchronous verification task.</returns>
    [Test]
    public async Task FixedSeedOracleReplayMatchesAcrossMovesPingPongAndMapTransitionsAsync()
    {
        var random = new Random(20260401);
        var mapA = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), 8);
        var mapB = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), 8);
        var oracleMapA = new BucketMap<int>(0x100, true, 1, 8);
        var oracleMapB = new BucketMap<int>(0x100, true, 1, 8);

        var observers = new List<OracleObserver>();
        var locateables = new List<ILocateable>();
        ushort nextId = 1;

        for (int i = 0; i < 6; i++)
        {
            var start = new Point((byte)(16 + (i * 12)), (byte)(32 + (i * 8)));
            int range = (i & 1) == 0 ? 8 : 16;
            var observer = new OracleObserver(nextId++, mapA, start, range);
            observers.Add(observer);
            locateables.Add(observer);
            await mapA.AddAsync(observer).ConfigureAwait(false);
        }

        for (int i = 0; i < 12; i++)
        {
            var start = new Point((byte)random.Next(0, 256), (byte)random.Next(0, 256));
            var map = (i & 1) == 0 ? mapA : mapB;
            var item = new PassiveLocateable(nextId++, map, start);
            locateables.Add(item);
            await map.AddAsync(item).ConfigureAwait(false);
        }

        AssertOracleState(observers, locateables, mapA, oracleMapA, oracleMapB);

        // Phase 1: Cross-bucket moves, teleports, and border coordinates.
        Point[] borderTargets = [new(0, 0), new(255, 255), new(0, 255), new(255, 0), new(7, 7), new(8, 8)];
        for (int step = 0; step < 200; step++)
        {
            var actor = locateables[random.Next(locateables.Count)];
            var target = step < borderTargets.Length
                ? borderTargets[step]
                : new Point((byte)random.Next(0, 256), (byte)random.Next(0, 256));
            var moveLock = actor is OracleObserver obs ? obs.MoveLock : new AsyncLock();
            await actor.CurrentMap!.MoveAsync(actor, target, moveLock, MoveType.Teleport).ConfigureAwait(false);
            AssertOracleState(observers, locateables, mapA, oracleMapA, oracleMapB);
        }

        // Phase 2: Boundary ping-pong moves.
        for (int step = 0; step < 200; step++)
        {
            var obs = observers[step % observers.Count];
            var target = (step & 1) == 0 ? new Point(15, 40) : new Point(16, 40);
            await obs.CurrentMap.MoveAsync(obs, target, obs.MoveLock, MoveType.Instant).ConfigureAwait(false);
            AssertOracleState(observers, locateables, mapA, oracleMapA, oracleMapB);
        }

        // Phase 3: Map transitions interleaved with movement.
        for (int step = 0; step < 60; step++)
        {
            var obs = observers[step % observers.Count];
            var oldMap = obs.CurrentMap;
            var newMap = ReferenceEquals(oldMap, mapA) ? mapB : mapA;
            await oldMap.RemoveAsync(obs).ConfigureAwait(false);
            Assert.That(obs.ObservingBuckets, Is.Empty);
            Assert.That(obs.Visible, Is.Empty);
            obs.CurrentMap = newMap;
            obs.Position = new Point((byte)random.Next(0, 256), (byte)random.Next(0, 256));
            await newMap.AddAsync(obs).ConfigureAwait(false);
            AssertOracleState(observers, locateables, mapA, oracleMapA, oracleMapB);
        }
    }

    private static void AssertBoundsMatchRange(BucketMap<int> map, Point point, int range)
    {
        var expected = map.GetBucketsInRange(point, range).ToArray();
        var bounds = map.GetBucketBounds(point, range);
        int index = 0;
        for (int x = bounds.MinX; x <= bounds.MaxX; x++)
        {
            for (int y = bounds.MinY; y <= bounds.MaxY; y++)
            {
                Assert.That(bounds.Contains(x, y), Is.True);
                Assert.That(map.GetBucket(x, y), Is.SameAs(expected[index++]));
            }
        }

        Assert.That(index, Is.EqualTo(expected.Length));
    }

    private static void AssertOracleState(
        List<OracleObserver> observers,
        List<ILocateable> locateables,
        GameMap mapA,
        BucketMap<int> oracleMapA,
        BucketMap<int> oracleMapB)
    {
        foreach (var obs in observers)
        {
            var oracleMap = ReferenceEquals(obs.CurrentMap, mapA) ? oracleMapA : oracleMapB;
            var bounds = oracleMap.GetBucketBounds(obs.Position, obs.InfoRange);
            int expectedBucketCount = (bounds.MaxX - bounds.MinX + 1) * (bounds.MaxY - bounds.MinY + 1);
            Assert.That(obs.ObservingBuckets.Count, Is.EqualTo(expectedBucketCount));
            Assert.That(new HashSet<Bucket<ILocateable>>(obs.ObservingBuckets, ReferenceEqualityComparer.Instance).Count,
                Is.EqualTo(expectedBucketCount));

            var expectedVisible = new HashSet<ILocateable>(ReferenceEqualityComparer.Instance);
            foreach (var item in locateables)
            {
                if (ReferenceEquals(item, obs) || !ReferenceEquals(item.CurrentMap, obs.CurrentMap))
                {
                    continue;
                }

                int bx = item.Position.X / 8;
                int by = item.Position.Y / 8;
                if (bounds.Contains(bx, by))
                {
                    expectedVisible.Add(item);
                }
            }

            Assert.That(obs.Visible.SetEquals(expectedVisible), Is.True,
                $"Visibility mismatch for observer {obs.Id} at {obs.Position}: expected {expectedVisible.Count}, got {obs.Visible.Count}.");
        }
    }

    private sealed class BucketArrayAllocationListener : EventListener
    {
        private int _bucketArrayAllocations;

        internal int BucketArrayAllocations => System.Threading.Volatile.Read(ref this._bucketArrayAllocations);

        protected override void OnEventSourceCreated(EventSource source)
        {
            if (source.Name == "Microsoft-Windows-DotNETRuntime")
            {
                this.EnableEvents(source, EventLevel.Verbose, (EventKeywords)1);
            }
        }

        protected override void OnEventWritten(EventWrittenEventArgs args)
        {
            if (args.EventId != 10 || args.PayloadNames is not { } names || args.Payload is not { } values)
            {
                return;
            }

            int nameIndex = names.IndexOf("TypeName");
            if (nameIndex < 0 || values[nameIndex] is not string typeName)
            {
                return;
            }

            if (typeName.Contains("Bucket`1", StringComparison.Ordinal) && typeName.EndsWith("[]", StringComparison.Ordinal))
            {
                System.Threading.Interlocked.Increment(ref this._bucketArrayAllocations);
            }
        }
    }

    private sealed class PassiveLocateable(ushort id, GameMap map, Point position) : ILocateable, ISupportIdUpdate
    {
        public ushort Id { get; set; } = id;

        public GameMap CurrentMap { get; set; } = map;

        public Point Position { get; set; } = position;
    }

    private sealed class OracleObserver(ushort id, GameMap map, Point position, int infoRange)
        : ILocateable, IBucketMapObserver, ISupportIdUpdate
    {
        public ushort Id { get; set; } = id;

        public GameMap CurrentMap { get; set; } = map;

        public Point Position { get; set; } = position;

        public int InfoRange { get; } = infoRange;

        public IList<Bucket<ILocateable>> ObservingBuckets { get; } = new ObservedBucketList();

        internal AsyncLock MoveLock { get; } = new();

        internal HashSet<ILocateable> Visible { get; } = new(ReferenceEqualityComparer.Instance);

        internal List<string> Events { get; } = [];

        public ValueTask LocateableAddedAsync(ILocateable item)
        {
            if (!ReferenceEquals(item, this))
            {
                this.Visible.Add(item);
            }

            return ValueTask.CompletedTask;
        }

        public ValueTask LocateableRemovedAsync(ILocateable item)
        {
            if (!ReferenceEquals(item, this))
            {
                this.Visible.Remove(item);
            }

            return ValueTask.CompletedTask;
        }

        public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> items)
        {
            this.Events.Add("Entered");
            foreach (var item in items)
            {
                if (!ReferenceEquals(item, this))
                {
                    this.Visible.Add(item);
                }
            }

            return ValueTask.CompletedTask;
        }

        public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> items)
        {
            this.Events.Add("Left");
            foreach (var item in items)
            {
                if (!ReferenceEquals(item, this))
                {
                    this.Visible.Remove(item);
                }
            }

            return ValueTask.CompletedTask;
        }
    }
}
