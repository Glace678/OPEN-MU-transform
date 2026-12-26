// <copyright file="BucketLazyReclaimTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;

/// <summary>Verifies lazy bucket instantiation, swap-remove storage, hysteresis trim, and drain reclamation.</summary>
[TestFixture]
public sealed class BucketLazyReclaimTests
{
    /// <summary>Verifies O(1) insert, swap-remove, duplicate rejection, and snapshot immutability.</summary>
    [Test]
    public void BucketSwapRemoveAndSnapshotImmutability()
    {
        var bucket = new Bucket<int>(4);
        Assert.That(bucket.Snapshot(), Is.SameAs(Array.Empty<int>()));

        Assert.That(bucket.Insert(10), Is.True);
        Assert.That(bucket.Insert(10), Is.False);
        Assert.That(bucket.Insert(20), Is.True);
        Assert.That(bucket.Insert(30), Is.True);
        Assert.That(bucket.Insert(40), Is.True);

        var snapBefore = bucket.Snapshot();
        Assert.That(snapBefore, Is.EquivalentTo(new[] { 10, 20, 30, 40 }));
        Assert.That(bucket.Snapshot(), Is.SameAs(snapBefore));

        // Remove middle element (triggers swap-remove with last element).
        Assert.That(bucket.Erase(20), Is.True);
        Assert.That(bucket.Erase(20), Is.False);
        Assert.That(bucket.Count, Is.EqualTo(3));

        // Previously captured snapshot must remain immutable.
        Assert.That(snapBefore, Is.EquivalentTo(new[] { 10, 20, 30, 40 }));
        Assert.That(bucket.Snapshot(), Is.EquivalentTo(new[] { 10, 30, 40 }));

        // Remove first, last, and final remaining elements.
        Assert.That(bucket.Erase(10), Is.True);
        Assert.That(bucket.Erase(30), Is.True);
        Assert.That(bucket.Erase(40), Is.True);
        Assert.That(bucket.Count, Is.Zero);
        Assert.That(bucket.Snapshot(), Is.SameAs(Array.Empty<int>()));
    }

    /// <summary>Verifies hysteresis trimming on partial drain and full capacity release on full drain.</summary>
    [Test]
    public void BucketHysteresisTrimOnPartialAndFullDrain()
    {
        var bucket = new Bucket<int>(4);
        for (int i = 0; i < 1000; i++)
        {
            Assert.That(bucket.Insert(i), Is.True);
        }

        int peakCapacity = bucket.Capacity;
        Assert.That(peakCapacity, Is.GreaterThanOrEqualTo(1000));

        // Drain to 200 items (<= 25% of peak) to trigger hysteresis trim.
        for (int i = 0; i < 800; i++)
        {
            Assert.That(bucket.Erase(i), Is.True);
        }

        Assert.That(bucket.Count, Is.EqualTo(200));
        Assert.That(bucket.Capacity, Is.LessThan(peakCapacity));

        // Drain completely to 0.
        for (int i = 800; i < 1000; i++)
        {
            Assert.That(bucket.Erase(i), Is.True);
        }

        Assert.That(bucket.Count, Is.Zero);
        Assert.That(bucket.Capacity, Is.LessThanOrEqualTo(16));
        Assert.That(bucket.Snapshot(), Is.SameAs(Array.Empty<int>()));
    }

    /// <summary>Verifies idle maps allocate zero buckets up front and reads of empty slots do not allocate.</summary>
    [Test]
    public void IdleMapDoesNotPreallocateBucketsAndReadsEmptyWithoutAllocating()
    {
        var bucketMap = new BucketMap<ILocateable>(0x100, false, 4, 8);
        Assert.That(bucketMap.AllocatedBucketCount, Is.Zero);
        Assert.That(bucketMap.ReadSnapshot(new Point(64, 64)), Is.SameAs(Array.Empty<ILocateable>()));
        Assert.That(bucketMap.GetInRange(new Point(64, 64), 16), Is.Empty);
        Assert.That(bucketMap.FindNearest<ILocateable>(new Point(64, 64), 16, _ => true), Is.Null);
        Assert.That(bucketMap.AllocatedBucketCount, Is.Zero);

        var manager = new BucketAreaOfInterestManager(8);
        Assert.That(manager.AllocatedBucketCount, Is.Zero);
        Assert.That(manager.GetInRange(new Point(100, 100), 12), Is.Empty);
        Assert.That(manager.FindNearest<ILocateable>(new Point(100, 100), 12, _ => true), Is.Null);
        Assert.That(manager.AllocatedBucketCount, Is.Zero);
    }

    /// <summary>Oracle-4: after 1000 players enter and leave a hotspot bucket, capacity trims and empty buckets reclaim.</summary>
    /// <returns>The async test task.</returns>
    [Test]
    public async Task Oracle4HotspotDrainReclaimsBucketAndCapacityAsync()
    {
        var manager = new BucketAreaOfInterestManager(8);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var hotspot = new Point(64, 64);
        var players = new SpatialLoadBenchmark.Fighter[1000];

        Assert.That(manager.AllocatedBucketCount, Is.Zero);
        for (int i = 0; i < players.Length; i++)
        {
            players[i] = new SpatialLoadBenchmark.Fighter(map, hotspot, 8);
            await manager.AddObjectAsync(players[i]).ConfigureAwait(false);
        }

        var hotspotBucket = players[0].NewBucket!;
        int peakCapacity = hotspotBucket.Capacity;
        Assert.That(hotspotBucket.Count, Is.EqualTo(1000));
        Assert.That(peakCapacity, Is.GreaterThanOrEqualTo(1000));
        Assert.That(manager.AllocatedBucketCount, Is.LessThan(1024));

        for (int i = 0; i < players.Length; i++)
        {
            await manager.RemoveObjectAsync(players[i]).ConfigureAwait(false);
        }

        Assert.That(hotspotBucket.Count, Is.Zero);
        Assert.That(hotspotBucket.Capacity, Is.LessThanOrEqualTo(16));
        Assert.That(manager.AllocatedBucketCount, Is.Zero);
    }

    /// <summary>Verifies buckets with attached ItemAdded or ItemRemoved handlers are not reclaimed until unsubscribed.</summary>
    /// <returns>The async test task.</returns>
    [Test]
    public async Task BucketWithEventSubscribersIsNotReclaimedUntilUnsubscribedAsync()
    {
        var manager = new BucketAreaOfInterestManager(8);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var npc = new NonPlayerCharacter(new(), new(), map) { Position = new Point(32, 32) };

        await manager.AddObjectAsync(npc).ConfigureAwait(false);
        var bucket = npc.NewBucket!;
        int addedCount = 0;
        int removedCount = 0;
        MUnique.OpenMU.PlugIns.AsyncEventHandler<ILocateable> onAdded = _ =>
        {
            addedCount++;
            return ValueTask.CompletedTask;
        };
        MUnique.OpenMU.PlugIns.AsyncEventHandler<ILocateable> onRemoved = _ =>
        {
            removedCount++;
            return ValueTask.CompletedTask;
        };

        bucket.ItemAdded += onAdded;
        await manager.RemoveObjectAsync(npc).ConfigureAwait(false);
        Assert.That(manager.AllocatedBucketCount, Is.EqualTo(1));

        await manager.AddObjectAsync(npc).ConfigureAwait(false);
        Assert.That(npc.NewBucket, Is.SameAs(bucket));
        Assert.That(addedCount, Is.EqualTo(1));

        bucket.ItemAdded -= onAdded;
        bucket.ItemRemoved += onRemoved;
        await manager.RemoveObjectAsync(npc).ConfigureAwait(false);
        Assert.That(removedCount, Is.EqualTo(1));
        Assert.That(manager.AllocatedBucketCount, Is.EqualTo(1));

        bucket.ItemRemoved -= onRemoved;
        await manager.AddObjectAsync(npc).ConfigureAwait(false);
        await manager.RemoveObjectAsync(npc).ConfigureAwait(false);
        Assert.That(manager.AllocatedBucketCount, Is.Zero);
    }

    /// <summary>Fixed-seed oracle replay verifying zero visibility mismatches across lazy creation and reclamation.</summary>
    /// <returns>The async test task.</returns>
    [Test]
    public async Task FixedSeedOracleReplayMatchesLazyBucketsAndReclamationAsync()
    {
        var random = new Random(424242);
        var manager = new BucketAreaOfInterestManager(8);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var fighters = Enumerable.Range(0, 12)
            .Select(i => new SpatialLoadBenchmark.Fighter(map, new Point((byte)(16 + (i * 4)), 16), 8))
            .ToArray();
        var npcs = Enumerable.Range(0, 18)
            .Select(i => new NonPlayerCharacter(new(), new(), map) { Position = new Point((byte)(16 + (i * 4)), 24) })
            .ToArray();
        var npcLocks = npcs.Select(_ => new AsyncLock()).ToArray();
        var activeFighters = new HashSet<SpatialLoadBenchmark.Fighter>();
        var activeNpcs = new HashSet<NonPlayerCharacter>();

        for (int step = 0; step < 300; step++)
        {
            if (step == 150)
            {
                // Full drain mid-replay to exercise complete reclamation and subsequent re-creation.
                foreach (var f in activeFighters.ToArray())
                {
                    await manager.RemoveObjectAsync(f).ConfigureAwait(false);
                    activeFighters.Remove(f);
                }

                foreach (var n in activeNpcs.ToArray())
                {
                    await manager.RemoveObjectAsync(n).ConfigureAwait(false);
                    activeNpcs.Remove(n);
                }

                Assert.That(manager.AllocatedBucketCount, Is.Zero);
                continue;
            }

            bool pickFighter = random.Next(2) == 0;
            var target = new Point((byte)random.Next(16, 120), (byte)random.Next(16, 120));
            if (pickFighter)
            {
                var f = fighters[random.Next(fighters.Length)];
                if (!activeFighters.Contains(f))
                {
                    f.Position = target;
                    await manager.AddObjectAsync(f).ConfigureAwait(false);
                    activeFighters.Add(f);
                }
                else if (random.Next(5) == 0)
                {
                    await manager.RemoveObjectAsync(f).ConfigureAwait(false);
                    activeFighters.Remove(f);
                }
                else
                {
                    await manager.MoveObjectAsync(f, target, f.MoveLock, MoveType.Teleport).ConfigureAwait(false);
                }
            }
            else
            {
                int idx = random.Next(npcs.Length);
                var n = npcs[idx];
                if (!activeNpcs.Contains(n))
                {
                    n.Position = target;
                    await manager.AddObjectAsync(n).ConfigureAwait(false);
                    activeNpcs.Add(n);
                }
                else if (random.Next(5) == 0)
                {
                    await manager.RemoveObjectAsync(n).ConfigureAwait(false);
                    activeNpcs.Remove(n);
                }
                else
                {
                    await manager.MoveObjectAsync(n, target, npcLocks[idx], MoveType.Instant).ConfigureAwait(false);
                }
            }

            if (step % 25 == 0)
            {
                VerifyVisibilityOracle(activeFighters, activeNpcs);
            }
        }

        VerifyVisibilityOracle(activeFighters, activeNpcs);

        foreach (var f in activeFighters.ToArray())
        {
            await manager.RemoveObjectAsync(f).ConfigureAwait(false);
        }

        foreach (var n in activeNpcs.ToArray())
        {
            await manager.RemoveObjectAsync(n).ConfigureAwait(false);
        }

        Assert.That(manager.AllocatedBucketCount, Is.Zero);
    }

    /// <summary>Concurrent lock-free FindNearest stress test racing against lazy bucket creation and reclamation.</summary>
    /// <returns>The async test task.</returns>
    [Test]
    public async Task ConcurrentFindNearestStressWithLazyCreationAndReclamationAsync()
    {
        var manager = new BucketAreaOfInterestManager(8);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var fighters = Enumerable.Range(0, 8)
            .Select(i => new SpatialLoadBenchmark.Fighter(map, new Point((byte)(16 + (i * 8)), 16), 8))
            .ToArray();
        var npcs = Enumerable.Range(0, 16)
            .Select(i => new NonPlayerCharacter(new(), new(), map) { Position = new Point((byte)(16 + (i * 4)), 24) })
            .ToArray();
        var npcLocks = npcs.Select(_ => new AsyncLock()).ToArray();
        using var cts = new CancellationTokenSource();
        long findCalls = 0;

        var readers = Enumerable.Range(0, 8).Select(i => Task.Run(() =>
        {
            var rand = new Random(9001 + i);
            while (!cts.IsCancellationRequested)
            {
                var p = new Point((byte)rand.Next(0, 128), (byte)rand.Next(0, 128));
                _ = manager.FindNearest<ILocateable>(p, 16, _ => true);
                Interlocked.Increment(ref findCalls);
            }
        })).ToArray();

        var writers = Enumerable.Range(0, 8).Select(i => Task.Run(async () =>
        {
            var rand = new Random(5001 + i);
            var fighter = fighters[i];
            var npcA = npcs[i * 2];
            var npcB = npcs[(i * 2) + 1];
            var lockA = npcLocks[i * 2];
            var lockB = npcLocks[(i * 2) + 1];

            for (int iter = 0; iter < 150; iter++)
            {
                var p1 = new Point((byte)rand.Next(8, 120), (byte)rand.Next(8, 120));
                var p2 = new Point((byte)rand.Next(8, 120), (byte)rand.Next(8, 120));
                fighter.Position = p1;
                npcA.Position = p2;
                await manager.AddObjectAsync(fighter).ConfigureAwait(false);
                await manager.AddObjectAsync(npcA).ConfigureAwait(false);
                await manager.AddObjectAsync(npcB).ConfigureAwait(false);
                await manager.MoveObjectAsync(fighter, p2, fighter.MoveLock, MoveType.Teleport).ConfigureAwait(false);
                await manager.MoveObjectAsync(npcA, p1, lockA, MoveType.Instant).ConfigureAwait(false);
                await manager.MoveObjectAsync(npcB, p2, lockB, MoveType.Instant).ConfigureAwait(false);
                await manager.RemoveObjectAsync(npcA).ConfigureAwait(false);
                await manager.RemoveObjectAsync(npcB).ConfigureAwait(false);
                await manager.RemoveObjectAsync(fighter).ConfigureAwait(false);
            }
        })).ToArray();

        await Task.WhenAll(writers).WaitAsync(TimeSpan.FromSeconds(60)).ConfigureAwait(false);
        cts.Cancel();
        await Task.WhenAll(readers).WaitAsync(TimeSpan.FromSeconds(10)).ConfigureAwait(false);

        Assert.That(findCalls, Is.GreaterThan(1000));
        Assert.That(manager.AllocatedBucketCount, Is.Zero);
    }

    private static void VerifyVisibilityOracle(
        HashSet<SpatialLoadBenchmark.Fighter> activeFighters,
        HashSet<NonPlayerCharacter> activeNpcs)
    {
        foreach (var npc in activeNpcs)
        {
            Assert.That(npc.NewBucket, Is.Not.Null);
            Assert.That(npc.NewBucket!.Count(x => ReferenceEquals(x, npc)), Is.EqualTo(1));
            int bx = npc.Position.X / 8;
            int by = npc.Position.Y / 8;
            foreach (var fighter in activeFighters)
            {
                bool expected = bx >= Math.Max(0, fighter.Position.X - 8) / 8
                    && bx <= Math.Min(248, fighter.Position.X + 8) / 8
                    && by >= Math.Max(0, fighter.Position.Y - 8) / 8
                    && by <= Math.Min(248, fighter.Position.Y + 8) / 8;
                Assert.That(fighter.ObservingBuckets.Contains(npc.NewBucket!), Is.EqualTo(expected));
                Assert.That(npc.Observers.Contains(fighter), Is.EqualTo(expected));
            }
        }
    }
}
