// <copyright file="SpatialEngineRaceTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Diagnostics;
using System.Threading;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;
using MonsterDefinition = MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition;

/// <summary>Black-box path contracts and forced overlap of real NPC, bucket and timer lifecycles.</summary>
[TestFixture]
public sealed class SpatialEngineRaceTests
{
    /// <summary>Reference oracle is independent: no production nodes, neighbour iteration or heuristic.</summary>
    [Test]
    public void WeightedPathsMatchOracle()
    {
        var random = new Random(3979);
        foreach (bool diagonals in new[] { true, false })
        {
            var finder = new PathFinder(new FullGridNetwork(diagonals)) { SearchLimit = 5000 };
            for (int trial = 0; trial < 160; trial++)
            {
                var grid = new byte[23, 19];
                for (int x = 0; x < 23; x++)
                {
                    for (int y = 0; y < 19; y++)
                    {
                        int cost = random.Next(7);
                        grid[x, y] = (byte)(cost == 0 ? 0 : cost | (random.Next(5) == 0 ? 128 : 0));
                    }
                }

                Point a = new((byte)random.Next(23), (byte)random.Next(19));
                Point b = new((byte)random.Next(23), (byte)random.Next(19));
                bool safe = trial % 2 == 0;
                var expected = Oracle(grid, a, b, safe, diagonals);
                var path = finder.FindPath(a, b, grid, safe);
                Assert.That(path is null, Is.EqualTo(expected < 0));
                if (path is null) { continue; }

                int costSum = 0;
                var current = a;
                foreach (var step in path)
                {
                    Assert.That(step.PreviousPoint, Is.EqualTo(current));
                    int dx = Math.Abs(step.X - current.X), dy = Math.Abs(step.Y - current.Y);
                    Assert.That(Math.Max(dx, dy), Is.EqualTo(1));
                    Assert.That(diagonals || dx + dy == 1, Is.True);
                    int cost = grid[step.X, step.Y];
                    Assert.That(safe || cost < 128, Is.True);
                    Assert.That(cost & 127, Is.Positive);
                    costSum += cost & 127;
                    current = step.Point;
                }

                Assert.That(current, Is.EqualTo(b));
                Assert.That(costSum, Is.EqualTo(expected));
            }
        }
    }

    [Test]
    public void ScopedEdgesUShapeAndReusablePrefix()
    {
        var grid = new byte[256, 256];
        for (int x = 0; x < 256; x++)
        {
            for (int y = 0; y < 256; y++) { grid[x, y] = 1; }
        }

        var finder = new PathFinder(new ScopedGridNetwork(maximumSegmentSideLength: 32, minimumSegmentSideLength: 32));
        for (int x = 104; x <= 114; x++)
        {
            grid[x, 101] = grid[x, 111] = 0;
        }

        for (int y = 101; y <= 111; y++) { grid[114, y] = 0; }
        Point a = new(112, 105), b = new(116, 105);
        var owned = finder.FindPath(a, b, grid, false)!;
        Assert.That(owned.Count, Is.GreaterThan(16));
        Span<PathResultNode> prefix = stackalloc PathResultNode[16];
        Assert.That(finder.FindPathPrefix(a, b, grid, false, prefix), Is.EqualTo(owned.Count));
        Assert.That(prefix.ToArray(), Is.EqualTo(owned.Take(16).ToArray()));
        var old = owned.ToArray();
        Assert.That(finder.FindPathPrefix(new(224, 254), new(255, 255), grid, false, prefix), Is.EqualTo(31));
        Assert.That(owned, Is.EqualTo(old));
        finder.SearchLimit = 1;
        Assert.That(finder.FindPath(a, b, grid, false), Is.Null);
        Assert.That(finder.FindPathPrefix(a, a, grid, false, prefix), Is.Zero);
        finder.MaximumDistance = 1;
        Assert.That(finder.FindPath(a, b, grid, false), Is.Null);
        Assert.That(finder.FindPath(a, a, grid, false, new CancellationToken(true)), Is.Null);
        var slot = typeof(ScopedGridNetwork).GetField("_generation", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!;
        var scoped = new ScopedGridNetwork();
        var wrap = new PathFinder(scoped);
        wrap.FindPath(new(201, 201), new(207, 207), grid, true);
        slot.SetValue(scoped, uint.MaxValue);
        Assert.That(wrap.FindPathPrefix(new(0, 1), new(7, 6), grid, true, prefix), Is.EqualTo(7));
    }

    [Test]
    public async Task AnOverlappingPoolLeaseAndSharedFinderStayIsolatedAsync()
    {
        var grid = new byte[64, 64];
        for (int x = 0; x < 64; x++) { for (int y = 0; y < 64; y++) { grid[x, y] = 1; } }
        using var pool = new LimitedObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 2);
        var shared = new PathFinder(new ScopedGridNetwork());
        var jobs = Enumerable.Range(0, 16).Select(i => Task.Run(async () =>
        {
            var prefix = new PathResultNode[4];
            for (int j = 0; j < 6250; j++)
            {
                var a = new Point((byte)((i * 3 + j % 8) % 48), (byte)(j % 48));
                var b = new Point((byte)(a.X + 7), (byte)(a.Y + 3));
                var f = (j & 1) == 0 ? shared : await pool.GetAsync().ConfigureAwait(false);
                try
                {
                    if (f.FindPathPrefix(a, b, grid, false, prefix) != 7 || prefix[0].PreviousPoint != a || prefix[3].X != a.X + 4)
                    {
                        throw new InvalidOperationException("Search contexts leaked.");
                    }
                }
                finally { if (!ReferenceEquals(f, shared)) { pool.Return(f); } }
            }
        }));
        await Task.WhenAll(jobs).WaitAsync(TimeSpan.FromSeconds(90)).ConfigureAwait(false);
    }

    /// <summary>One hundred thousand real cross/same-bucket changes, competing on both viewers and targets.</summary>
    [Test]
    public async Task HundredThousandTransitionsKeepBothEndsSymmetricAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var fighters = Enumerable.Range(0, 8).Select(i => new SpatialLoadBenchmark.Fighter(map, new((byte)(8 + i), 8), 8)).ToArray();
        var npcs = Enumerable.Range(0, 12).Select(i => new NonPlayerCharacter(new(), new(), map) { Position = new((byte)(8 + i), 8) }).ToArray();
        foreach (var viewer in fighters) { await map.AddAsync(viewer).ConfigureAwait(false); }
        foreach (var target in npcs) { await map.AddAsync(target).ConfigureAwait(false); }
        var locks = npcs.Select(_ => new AsyncLock()).ToArray();
        var jobs = Enumerable.Range(0, 16).Select(i => Task.Run(async () =>
        {
            var rand = new Random(31 + i);
            for (int j = 0; j < 6250; j++)
            {
                var p = new Point((byte)(8 + rand.Next(48)), (byte)(8 + rand.Next(48)));
                if ((j & 1) == 0)
                {
                    var viewer = fighters[rand.Next(fighters.Length)];
                    await map.MoveAsync(viewer, p, viewer.MoveLock, MoveType.Teleport).ConfigureAwait(false);
                }
                else
                {
                    int k = rand.Next(npcs.Length);
                    await map.MoveAsync(npcs[k], p, locks[k], MoveType.Instant).ConfigureAwait(false);
                }
            }
        }));
        await Task.WhenAll(jobs).WaitAsync(TimeSpan.FromSeconds(120)).ConfigureAwait(false);
        foreach (var n in npcs)
        {
            Assert.That(n.NewBucket!.Count(x => ReferenceEquals(x, n)), Is.EqualTo(1));
            foreach (var f in fighters)
            {
                int bx = n.Position.X / 8, by = n.Position.Y / 8;
                bool expected = bx >= (f.Position.X - 8) / 8 && bx <= (f.Position.X + 8) / 8
                    && by >= (f.Position.Y - 8) / 8 && by <= (f.Position.Y + 8) / 8;
                Assert.That(f.ObservingBuckets.Contains(n.NewBucket!), Is.EqualTo(expected));
                Assert.That(n.Observers.Contains(f), Is.EqualTo(expected));
            }
        }

        await Task.WhenAll(fighters.Select(f => map.RemoveAsync(f).AsTask())).ConfigureAwait(false);
        Assert.That(npcs.All(n => n.Observers.Count == 0), Is.True);
        // A movement delivered after its exit cannot materialize the entity again.
        var removed = npcs[0];
        await map.RemoveAsync(removed).ConfigureAwait(false);
        await map.MoveAsync(removed, new(0, 0), locks[0], MoveType.Instant).ConfigureAwait(false);
        Assert.That(removed.NewBucket, Is.Null);
    }

    [Test]
    public async Task StopWaitsForInFlightAndDormantQueuesDontTickAsync()
    {
        var scheduler = new MapAiScheduler();
        var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        int calls = 0;
        bool cancelled = false;
        var job = scheduler.Schedule(12, TimeSpan.FromMilliseconds(2), async token =>
        {
            Interlocked.Increment(ref calls);
            entered.TrySetResult();
            await release.Task.ConfigureAwait(false);
            cancelled = token.IsCancellationRequested;
        });
        await entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var stop = job.Stop();
        Assert.That(stop.IsCompleted, Is.False);
        var mapStop = scheduler.StopAsync();
        Assert.That(mapStop.IsCompleted, Is.False);
        release.TrySetResult();
        await Task.WhenAll(stop, mapStop).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await Task.Delay(20).ConfigureAwait(false);
        Assert.That(calls, Is.EqualTo(1));
        Assert.That(cancelled, Is.True);
    }

    /// <summary>Closed schedulers return a shared pre-stopped registration with zero allocations.</summary>
    [Test]
    public async Task ClosedSchedulerScheduleAllocatesZeroBytesAsync()
    {
        var scheduler = new MapAiScheduler();
        await scheduler.StopAsync().ConfigureAwait(false);

        Func<CancellationToken, ValueTask> tick = static _ => ValueTask.CompletedTask;
        var warmup = scheduler.Schedule(1, TimeSpan.FromMilliseconds(50), tick);
        await warmup.Stop().ConfigureAwait(false);

        long beforeBytes = GC.GetAllocatedBytesForCurrentThread();
        for (ushort id = 0; id < 1000; id++)
        {
            var registration = scheduler.Schedule(id, TimeSpan.FromMilliseconds(50), tick);
            var stopTask = registration.Stop();
            if (!registration.Token.IsCancellationRequested || !stopTask.IsCompletedSuccessfully)
            {
                Assert.Fail("Closed scheduler returned an active or incomplete registration.");
            }
        }

        long allocatedBytes = GC.GetAllocatedBytesForCurrentThread() - beforeBytes;
        Assert.That(allocatedBytes, Is.Zero);
    }

    /// <summary>Repeated and concurrent stops dispose registration CTS without ObjectDisposedException.</summary>
    [Test]
    public async Task RepeatedAndConcurrentStopDisposesCtsSafelyAsync()
    {
        var sourceField = typeof(MapAiScheduler.Registration).GetField(
            "_source",
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!;
        var scheduler = new MapAiScheduler();
        Func<CancellationToken, ValueTask> noop = static _ => ValueTask.CompletedTask;

        for (ushort i = 0; i < 500; i++)
        {
            var reg = scheduler.Schedule(i, TimeSpan.FromHours(1), noop);
            var source = (CancellationTokenSource)sourceField.GetValue(reg)!;
            await Task.WhenAll(reg.Stop(), reg.Stop(), reg.Stop()).ConfigureAwait(false);
            Assert.That(reg.Token.IsCancellationRequested, Is.True);
            Assert.Throws<ObjectDisposedException>(() => _ = source.Token);
        }

        // Concurrent Stop() while a tick is in-flight must wait for drain before disposing _source.
        for (ushort i = 0; i < 32; i++)
        {
            var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            bool observedCancellation = false;
            var reg = scheduler.Schedule(i, TimeSpan.FromMilliseconds(1), async token =>
            {
                entered.TrySetResult();
                await release.Task.ConfigureAwait(false);
                observedCancellation = token.IsCancellationRequested;
            });
            var source = (CancellationTokenSource)sourceField.GetValue(reg)!;
            await entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

            var firstStop = reg.Stop();
            var concurrentStops = Enumerable.Range(0, 8)
                .Select(_ => Task.Run(() => reg.Stop()))
                .Append(firstStop)
                .ToArray();
            release.TrySetResult();
            await Task.WhenAll(concurrentStops).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

            Assert.That(observedCancellation, Is.True);
            Assert.That(reg.Token.IsCancellationRequested, Is.True);
            Assert.Throws<ObjectDisposedException>(() => _ = source.Token);
        }

        await scheduler.StopAsync().ConfigureAwait(false);
    }

    /// <summary>Post-burst idle shards trim oversized heap backing buffers.</summary>
    [Test]
    public async Task PostBurstIdleHeapCapacityShrinksAsync()
    {
        var shardsField = typeof(MapAiScheduler).GetField(
            "_shards",
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!;
        var shardType = typeof(MapAiScheduler).GetNestedType(
            "Shard",
            System.Reflection.BindingFlags.NonPublic)!;
        var heapField = shardType.GetField(
            "_heap",
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!;

        var scheduler = new MapAiScheduler();
        Func<CancellationToken, ValueTask> noop = static _ => ValueTask.CompletedTask;
        const int burstCount = 1024;
        var registrations = new MapAiScheduler.Registration[burstCount];
        for (int i = 0; i < burstCount; i++)
        {
            registrations[i] = scheduler.Schedule((ushort)i, TimeSpan.FromHours(1), noop);
        }

        var shards = (Array)shardsField.GetValue(scheduler)!;
        foreach (var shard in shards)
        {
            var heap = (List<MapAiScheduler.Registration>)heapField.GetValue(shard)!;
            Assert.That(heap.Capacity, Is.GreaterThan(64));
        }

        foreach (var reg in registrations)
        {
            await reg.Stop().ConfigureAwait(false);
        }

        foreach (var shard in shards)
        {
            var heap = (List<MapAiScheduler.Registration>)heapField.GetValue(shard)!;
            Assert.That(heap.Count, Is.Zero);
            Assert.That(heap.Capacity, Is.LessThanOrEqualTo(64));
        }

        await scheduler.StopAsync().ConfigureAwait(false);
    }

    [Test]
    public async Task EqualDueRegistrationsPopInFifoOrderAsync()
    {
        const int registrationCount = 32;
        const int removedIndex = 5;
        int[] expected = Enumerable.Range(0, registrationCount).Where(i => i != removedIndex).ToArray();

        for (int run = 0; run < 5; run++)
        {
            var shard = new MapAiScheduler.Shard();
            var order = new List<int>(expected.Length);
            var done = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var registrations = new MapAiScheduler.Registration[registrationCount];

            // Retry setup if the 1 ms tick clock advances mid-batch so all items share an identical Due.
            for (int attempt = 0; attempt < 20; attempt++)
            {
                order.Clear();
                done = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
                for (int i = 0; i < registrationCount; i++)
                {
                    int id = i;
                    registrations[i] = shard.Add(25, 0, _ =>
                    {
                        if (order.Count < expected.Length)
                        {
                            order.Add(id);
                            if (order.Count == expected.Length)
                            {
                                done.TrySetResult();
                            }
                        }

                        return ValueTask.CompletedTask;
                    });
                }

                if (registrations[0].Due == registrations[^1].Due)
                {
                    break;
                }

                await shard.StopAsync().ConfigureAwait(false);
                shard = new MapAiScheduler.Shard();
            }

            Assert.That(registrations.All(r => r.Due == registrations[0].Due), Is.True);
            await registrations[removedIndex].Stop().ConfigureAwait(false);
            await done.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            await shard.StopAsync().ConfigureAwait(false);
            Assert.That(order, Is.EqualTo(expected));
        }
    }

    /// <summary>A Task.Run child spawned from a tick must still await in-flight ticks on sibling shards and later ticks.</summary>
    [Test]
    public async Task StopAsyncFromDetachedTaskRunAwaitsSiblingShardAndSubsequentTicksAsync()
    {
        var scheduler = new MapAiScheduler();
        var shard1Entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseShard1 = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var shard0Tick2Entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseShard0Tick2 = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var triggerStop = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var detachedStop = new TaskCompletionSource<Task>(TaskCreationOptions.RunContinuationsAsynchronously);
        bool shard1Cancelled = false;
        int shard0Calls = 0;

        scheduler.Schedule(1, TimeSpan.FromMilliseconds(2), async token =>
        {
            shard1Entered.TrySetResult();
            await releaseShard1.Task.ConfigureAwait(false);
            shard1Cancelled = token.IsCancellationRequested;
        });
        await shard1Entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        scheduler.Schedule(0, TimeSpan.FromMilliseconds(2), async ct =>
        {
            _ = ct;
            int call = Interlocked.Increment(ref shard0Calls);
            if (call == 1)
            {
                _ = Task.Run(async () =>
                {
                    await triggerStop.Task.ConfigureAwait(false);
                    detachedStop.TrySetResult(scheduler.StopAsync());
                });
                return;
            }

            shard0Tick2Entered.TrySetResult();
            await releaseShard0Tick2.Task.ConfigureAwait(false);
        });

        await shard0Tick2Entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        triggerStop.TrySetResult();
        var stopTask = await detachedStop.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(stopTask.IsCompleted, Is.False);
        releaseShard0Tick2.TrySetResult();
        await Task.Delay(20).ConfigureAwait(false);
        Assert.That(stopTask.IsCompleted, Is.False);

        releaseShard1.TrySetResult();
        await stopTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(shard1Cancelled, Is.True);
    }

    /// <summary>A tick calling StopAsync directly must await other shards without deadlocking on itself.</summary>
    [Test]
    public async Task DirectReentrantStopAsyncAwaitsOtherShardsWithoutDeadlockingAsync()
    {
        var scheduler = new MapAiScheduler();
        var shard1Entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseShard1 = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var reentrantStopStarted = new TaskCompletionSource<Task>(TaskCreationOptions.RunContinuationsAsynchronously);
        var shard0Finished = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        bool shard0Cancelled = false;
        bool shard1Cancelled = false;

        scheduler.Schedule(1, TimeSpan.FromMilliseconds(2), async token =>
        {
            shard1Entered.TrySetResult();
            await releaseShard1.Task.ConfigureAwait(false);
            shard1Cancelled = token.IsCancellationRequested;
        });
        await shard1Entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        scheduler.Schedule(0, TimeSpan.FromMilliseconds(2), async token =>
        {
            var stopTask = scheduler.StopAsync();
            reentrantStopStarted.TrySetResult(stopTask);
            await stopTask.ConfigureAwait(false);
            shard0Cancelled = token.IsCancellationRequested;
            shard0Finished.TrySetResult();
        });

        var stop = await reentrantStopStarted.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await Task.Delay(20).ConfigureAwait(false);
        Assert.That(stop.IsCompleted, Is.False);

        releaseShard1.TrySetResult();
        await Task.WhenAll(stop, shard0Finished.Task).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(shard0Cancelled, Is.True);
        Assert.That(shard1Cancelled, Is.True);
    }

    /// <summary>Faults on a skipped reentrant registration stop are observed and traced.</summary>
    [Test]
    public async Task ReentrantStopAsyncObservesSkippedRegistrationFaultsAsync()
    {
        var scheduler = new MapAiScheduler();
        var tickDone = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var traceCaptured = new TaskCompletionSource<string>(TaskCreationOptions.RunContinuationsAsynchronously);
        var listener = new CapturingTraceListener(traceCaptured);
        CancellationTokenRegistration callback = default;
        System.Diagnostics.Trace.Listeners.Add(listener);
        try
        {
            scheduler.Schedule(0, TimeSpan.FromMilliseconds(2), async token =>
            {
                callback = token.Register(
                    static () => throw new InvalidOperationException("reentrant-stop-boom"));
                await scheduler.StopAsync().ConfigureAwait(false);
                tickDone.TrySetResult();
            });

            await tickDone.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            var message = await traceCaptured.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(message, Does.Contain("Map AI scheduler stop failed"));
            Assert.That(message, Does.Contain("reentrant-stop-boom"));
        }
        finally
        {
            callback.Dispose();
            System.Diagnostics.Trace.Listeners.Remove(listener);
        }
    }

    /// <summary>Verifies deterministic AI phase jitter spreads across 100 ms buckets and caps long periods.</summary>
    [Test]
    public async Task ScheduleJitterSpreadsAcrossAttackDelayAndCapsLongPeriodsAsync()
    {
        const int npcCount = 1000;
        const int periodMs = 1500;
        const int bucketWidthMs = 100;
        var buckets = new int[periodMs / bucketWidthMs];
        var scheduler = new MapAiScheduler();

        try
        {
            for (ushort id = 1; id <= npcCount; id++)
            {
                long firstJitterMs = MapAiScheduler.ComputeJitterMs(id, periodMs);
                long repeatedJitterMs = MapAiScheduler.ComputeJitterMs(id, periodMs);
                Assert.That(repeatedJitterMs, Is.EqualTo(firstJitterMs));
                Assert.That(firstJitterMs, Is.InRange(0, periodMs - 1));
                buckets[firstJitterMs / bucketWidthMs]++;

                long beforeMs = Environment.TickCount64;
                var registration = scheduler.Schedule(
                    id,
                    TimeSpan.FromMilliseconds(periodMs),
                    _ => ValueTask.CompletedTask);
                long afterMs = Environment.TickCount64;
                Assert.That(registration.Due, Is.GreaterThanOrEqualTo(beforeMs + periodMs + firstJitterMs));
                Assert.That(registration.Due, Is.LessThanOrEqualTo(afterMs + periodMs + firstJitterMs));
            }

            int maxBucketCount = buckets.Max();
            Assert.That(maxBucketCount, Is.LessThanOrEqualTo(npcCount * 15 / 100));
            Assert.That(buckets.All(count => count > 0), Is.True);

            for (ushort id = 0; id < 64; id++)
            {
                long zeroPeriodJitterMs = MapAiScheduler.ComputeJitterMs(id, 0);
                Assert.That(zeroPeriodJitterMs, Is.InRange(0, 99));

                long longPeriodJitterMs = MapAiScheduler.ComputeJitterMs(id, 60_000);
                Assert.That(longPeriodJitterMs, Is.InRange(0, 1999));
            }

            var zeroRegistration = scheduler.Schedule(7, TimeSpan.Zero, _ => ValueTask.CompletedTask);
            Assert.That(zeroRegistration.Period, Is.Zero);
        }
        finally
        {
            await scheduler.StopAsync().ConfigureAwait(false);
        }
    }

    /// <summary>Repeated idle-to-active cycles reuse at most 4 shard timers and dispose them on StopAsync.</summary>
    [Test]
    public async Task IdleToActiveCyclesReuseShardTimersAndDisposeOnStopAsync()
    {
        const System.Reflection.BindingFlags PrivateInstance =
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic;
        var shardsField = typeof(MapAiScheduler).GetField("_shards", PrivateInstance)!;
        var timerField = typeof(MapAiScheduler.Shard).GetField("_timer", PrivateInstance)!;
        Timer?[] ReadTimers(MapAiScheduler s) =>
            ((MapAiScheduler.Shard[])shardsField.GetValue(s)!).Select(sh => (Timer?)timerField.GetValue(sh)).ToArray();

        var unused = new MapAiScheduler();
        Assert.That(ReadTimers(unused), Has.All.Null);
        await unused.StopAsync().ConfigureAwait(false);
        Assert.That(ReadTimers(unused), Has.All.Null);

        var scheduler = new MapAiScheduler();
        var seenTimers = new HashSet<Timer>(ReferenceEqualityComparer.Instance);
        int ticks = 0;

        for (int cycle = 0; cycle < 25; cycle++)
        {
            bool verifyTicks = cycle == 0 || cycle == 24;
            var period = verifyTicks ? TimeSpan.FromMilliseconds(5) : TimeSpan.FromSeconds(5);
            TaskCompletionSource[]? tickSignals = verifyTicks
                ? Enumerable.Range(0, 4)
                    .Select(_ => new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously))
                    .ToArray()
                : null;
            var regs = new MapAiScheduler.Registration[4];
            for (ushort id = 0; id < 4; id++)
            {
                int shardIdx = id;
                regs[id] = scheduler.Schedule(id, period, _ =>
                {
                    Interlocked.Increment(ref ticks);
                    tickSignals?[shardIdx].TrySetResult();
                    return ValueTask.CompletedTask;
                });
            }

            if (tickSignals is not null)
            {
                await Task.WhenAll(tickSignals.Select(t => t.Task))
                    .WaitAsync(TimeSpan.FromSeconds(5))
                    .ConfigureAwait(false);
            }

            foreach (var timer in ReadTimers(scheduler))
            {
                Assert.That(timer, Is.Not.Null);
                seenTimers.Add(timer!);
            }

            await Task.WhenAll(regs.Select(r => r.Stop()))
                .WaitAsync(TimeSpan.FromSeconds(5))
                .ConfigureAwait(false);
            if (verifyTicks)
            {
                int idleStartTicks = Volatile.Read(ref ticks);
                await Task.Delay(35).ConfigureAwait(false);
                Assert.That(Volatile.Read(ref ticks), Is.EqualTo(idleStartTicks));
            }
        }

        Assert.That(seenTimers.Count, Is.LessThanOrEqualTo(4));
        Assert.That(ReadTimers(scheduler), Has.All.Not.Null);

        await scheduler.StopAsync().ConfigureAwait(false);
        Assert.That(ReadTimers(scheduler), Has.All.Null);

        var postStop = scheduler.Schedule(0, TimeSpan.FromMilliseconds(5), _ => ValueTask.CompletedTask);
        await postStop.Stop().ConfigureAwait(false);
        Assert.That(ReadTimers(scheduler), Has.All.Null);
    }

    /// <summary>Verifies >256 simultaneous overdue items drain without per-batch timer gaps.</summary>
    [Test]
    public async Task OverdueBacklogDrainsWithoutTimerWheelGapsAndStopsCleanlyAsync()
    {
        const int registrationCount = 1280;
        var shard = new MapAiScheduler.Shard();
        var warmupDone = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var warmup = shard.Add(1, 0, _ =>
        {
            warmupDone.TrySetResult();
            return ValueTask.CompletedTask;
        });
        await warmupDone.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await warmup.Stop().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var waveDone = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var tickTimestamps = new long[registrationCount];
        int completedCount = 0;

        for (int i = 0; i < registrationCount; i++)
        {
            int index = i;
            shard.Add(40, 0, _ =>
            {
                long now = Stopwatch.GetTimestamp();
                if (Interlocked.CompareExchange(ref tickTimestamps[index], now, 0) == 0
                    && Interlocked.Increment(ref completedCount) == registrationCount)
                {
                    waveDone.TrySetResult();
                }

                return ValueTask.CompletedTask;
            });
        }

        await waveDone.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await shard.StopAsync().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        long firstTimestamp = tickTimestamps.Min();
        var latenessMs = tickTimestamps
            .Select(t => Stopwatch.GetElapsedTime(firstTimestamp, t).TotalMilliseconds)
            .OrderBy(ms => ms)
            .ToArray();
        double p50 = latenessMs[registrationCount / 2];
        double p95 = latenessMs[(registrationCount * 95) / 100];
        double p99 = latenessMs[(registrationCount * 99) / 100];
        double max = latenessMs[^1];
        TestContext.Progress.WriteLine(
            $"BACKLOG_1280 count={registrationCount} p50Ms={p50:F2} p95Ms={p95:F2} p99Ms={p99:F2} maxMs={max:F2}");
        Assert.That(completedCount, Is.EqualTo(registrationCount));
        Assert.That(p99, Is.LessThan(15.0));
    }

    /// <summary>Verifies StopAsync does not deadlock when invoked mid-drain across an overdue backlog.</summary>
    [Test]
    public async Task StopAsyncDuringOverdueMultiSliceDrainCompletesWithoutDeadlockAsync()
    {
        const int registrationCount = 512;
        var shard = new MapAiScheduler.Shard();
        var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        int ticksAfterStop = 0;
        int stopped = 0;

        for (int i = 0; i < registrationCount; i++)
        {
            shard.Add(20, 0, async token =>
            {
                if (Volatile.Read(ref stopped) != 0)
                {
                    Interlocked.Increment(ref ticksAfterStop);
                }

                firstEntered.TrySetResult();
                await release.Task.ConfigureAwait(false);
                _ = token.IsCancellationRequested;
            });
        }

        await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var stopTask = shard.StopAsync();
        release.TrySetResult();
        await stopTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Volatile.Write(ref stopped, 1);
        await Task.Delay(30).ConfigureAwait(false);

        Assert.That(ticksAfterStop, Is.Zero);
    }

    [Test]
    public async Task SlowSynchronousTickDoesNotStallSameShardFastTicksAsync()
    {
        var scheduler = new MapAiScheduler();
        const int PeriodMs = 20;
        const int SlowTickMs = 60;
        const int TargetSamples = 120;
        var delaysMs = new double[TargetSamples];
        int sampleCount = 0;
        int slowTicks = 0;
        var enoughSamples = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        // Shard 0: id 0 is slow (60 ms synchronous tick); ids 4, 8, 12, 16 share shard 0.
        scheduler.Schedule(0, TimeSpan.FromMilliseconds(PeriodMs), _ =>
        {
            Thread.Sleep(SlowTickMs);
            Interlocked.Increment(ref slowTicks);
            return ValueTask.CompletedTask;
        });

        for (int i = 0; i < 4; i++)
        {
            long previousTicks = 0;
            ushort fastId = (ushort)((i + 1) * 4);
            scheduler.Schedule(fastId, TimeSpan.FromMilliseconds(PeriodMs), _ =>
            {
                long nowTicks = Stopwatch.GetTimestamp();
                long prev = Interlocked.Exchange(ref previousTicks, nowTicks);
                if (prev == 0 || Volatile.Read(ref slowTicks) < 2)
                {
                    return ValueTask.CompletedTask;
                }

                double intervalMs = (nowTicks - prev) * 1000.0 / Stopwatch.Frequency;
                int idx = Interlocked.Increment(ref sampleCount) - 1;
                if (idx < TargetSamples)
                {
                    delaysMs[idx] = Math.Max(0.0, intervalMs - PeriodMs);
                }

                if (idx + 1 >= TargetSamples)
                {
                    enoughSamples.TrySetResult();
                }

                return ValueTask.CompletedTask;
            });
        }

        try
        {
            await enoughSamples.Task.WaitAsync(TimeSpan.FromSeconds(10)).ConfigureAwait(false);
        }
        finally
        {
            await scheduler.StopAsync().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        }

        Array.Sort(delaysMs);
        double p50Ms = delaysMs[TargetSamples / 2];
        double p95Ms = delaysMs[(TargetSamples * 95) / 100];
        double p99Ms = delaysMs[(TargetSamples * 99) / 100];
        TestContext.Progress.WriteLine(
            $"SHARD_FAIRNESS slowTicks={slowTicks} samples={TargetSamples} p50Ms={p50Ms:F2} p95Ms={p95Ms:F2} p99Ms={p99Ms:F2}");

        Assert.That(slowTicks, Is.GreaterThanOrEqualTo(5));
        // Keep thresholds well below SlowTickMs (60 ms) while allowing 15.6 ms OS timer quantization on Windows/CI VMs.
        Assert.That(p50Ms, Is.LessThan(15.0));
        Assert.That(p95Ms, Is.LessThan(25.0));
    }

    [Test]
    public async Task OffloadedSlowTickPreservesStopAndReentrantStopInvariantsAsync()
    {
        var scheduler = new MapAiScheduler();
        var secondTickEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseSecondTick = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var fastTicksWhileBlocked = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        int ticks = 0;
        int fastTicks = 0;
        bool cancelled = false;

        var job = scheduler.Schedule(4, TimeSpan.FromMilliseconds(2), async token =>
        {
            int count = Interlocked.Increment(ref ticks);
            if (count == 1)
            {
                Thread.Sleep(5);
                return;
            }

            secondTickEntered.TrySetResult();
            await releaseSecondTick.Task.ConfigureAwait(false);
            cancelled = token.IsCancellationRequested;
            await scheduler.StopAsync().ConfigureAwait(false);
        });

        // Same shard (id 8 % 4 == id 4 % 4) must keep ticking while the slow tick is active.
        scheduler.Schedule(8, TimeSpan.FromMilliseconds(2), _ =>
        {
            if (secondTickEntered.Task.IsCompleted && Interlocked.Increment(ref fastTicks) >= 3)
            {
                fastTicksWhileBlocked.TrySetResult();
            }

            return ValueTask.CompletedTask;
        });

        await secondTickEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await fastTicksWhileBlocked.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var stop = job.Stop();
        Assert.That(stop.IsCompleted, Is.False);
        var mapStop = scheduler.StopAsync();
        Assert.That(mapStop.IsCompleted, Is.False);
        releaseSecondTick.TrySetResult();
        await Task.WhenAll(stop, mapStop).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(ticks, Is.EqualTo(2));
        Assert.That(cancelled, Is.True);
    }

    [Test]
    public async Task RemoveAndDisposeDuringRespawnCannotResurrectOrAttackAsync()
    {
        var game = GameContextTestHelper.CreateGameContext();
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var fighter = new SpatialLoadBenchmark.Fighter(map, new(40, 40), 8);
        var def = new MonsterDefinition { ObjectKind = NpcObjectKind.Monster, AttackDelay = TimeSpan.FromMilliseconds(3), RespawnDelay = TimeSpan.FromMilliseconds(35), ViewRange = 12, AttackRange = 3 };
        var spawn = new MonsterSpawnArea { MonsterDefinition = def, GameMap = map.Definition, X1 = 40, X2 = 40, Y1 = 40, Y2 = 40, MaximumHealthOverride = 5, SpawnTrigger = SpawnTrigger.Automatic };
        var ai = new HeldAi();
        var m = new Monster(spawn, def, map, NullDropGenerator.Instance, ai, game.PlugInManager, game.PathFinderPool);
        m.Initialize();
        await map.AddAsync(m).ConfigureAwait(false);
        m.OnSpawn();
        await map.AddAsync(fighter).ConfigureAwait(false);
        await ai.Started.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await m.ReflectDamageAsync(fighter, 99).ConfigureAwait(false);
        Assert.That(m.IsAlive, Is.False);
        // Respawn the same object while the previous life is suspended in CanAttackAsync.
        for (int i = 0; !m.IsAlive && i < 200; i++) { await Task.Delay(5).ConfigureAwait(false); }
        Assert.That(m.IsAlive, Is.True);
        await map.RemoveAsync(fighter).ConfigureAwait(false);
        ai.Resume.TrySetResult();
        await Task.Delay(20).ConfigureAwait(false);
        Assert.That(ai.HasTarget, Is.False);
        await m.ReflectDamageAsync(fighter, 99).ConfigureAwait(false);
        await map.RemoveAsync(m).ConfigureAwait(false);
        await m.DisposeAsync().ConfigureAwait(false);
        await Task.Delay(75).ConfigureAwait(false);
        Assert.That(m.IsAlive, Is.False);
        Assert.That(map.GetObject(m.Id), Is.Null);
        Assert.That(m.NewBucket, Is.Null);
        (game as IDisposable)?.Dispose();
    }

    [Test]
    public async Task BucketAwaitsEvenTheNonfinalAsyncSubscriberAsync()
    {
        var bucket = new Bucket<int>(2);
        var started = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        int finished = 0;
        bucket.ItemAdded += async _ =>
        {
            started.TrySetResult();
            await release.Task.ConfigureAwait(false);
            Interlocked.Increment(ref finished);
        };
        bucket.ItemAdded += _ => ValueTask.CompletedTask;
        var adding = bucket.AddAsync(7).AsTask();
        await started.Task.ConfigureAwait(false);
        Assert.That(adding.IsCompleted, Is.False);
        release.TrySetResult();
        await adding.WaitAsync(TimeSpan.FromSeconds(3)).ConfigureAwait(false);
        Assert.That(finished, Is.EqualTo(1));
        Assert.That(bucket.ToArray(), Is.EqualTo(new[] { 7 }));
    }

    [Test]
    public async Task SameMapRespawnRestoresMembershipWithoutReissuingIdAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(2), 8);
        var npc = new NonPlayerCharacter(new(), new(), map);
        await map.AddAsync(npc).ConfigureAwait(false);
        var id = npc.Id;
        await map.InitRespawnAsync(npc).ConfigureAwait(false);
        Assert.That(npc.NewBucket, Is.Null);
        await map.AddAsync(npc).ConfigureAwait(false);
        Assert.That(npc.NewBucket, Is.Not.Null);
        Assert.That(npc.Id, Is.EqualTo(id));
        await Task.WhenAll(Enumerable.Range(0, 32).Select(_ => map.AddAsync(npc).AsTask())).ConfigureAwait(false);
        Assert.That(npc.NewBucket!.Count, Is.EqualTo(1));
    }

    [Test]
    public async Task ReentrantViewCanAwaitItsOwnTeleportAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(2), 8);
        var viewer = new SpatialLoadBenchmark.Fighter(map, new(16, 16), 8);
        var npc = new NonPlayerCharacter(new(), new(), map) { Position = viewer.Position };
        await map.AddAsync(viewer).ConfigureAwait(false);
        viewer.BeforeAdd = async item =>
        {
            if (ReferenceEquals(npc, item))
            {
                await map.MoveAsync(viewer, new(180, 180), viewer.MoveLock, MoveType.Teleport).ConfigureAwait(false);
            }
        };
        await map.AddAsync(npc).AsTask().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(viewer.ObservingBuckets.Contains(npc.NewBucket!), Is.False);
        Assert.That(npc.Observers.Contains(viewer), Is.False);
    }

    [Test]
    public async Task PooledPathStartedBeforeTeleportCannotMoveNewPositionAsync()
    {
        var game = GameContextTestHelper.CreateGameContext();
        using var pool = new LimitedObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 1);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(2), 8);
        var def = new MonsterDefinition { ObjectKind = NpcObjectKind.Monster };
        var spawn = new MonsterSpawnArea { MonsterDefinition = def, GameMap = map.Definition, X1 = 16, X2 = 16, Y1 = 16, Y2 = 16, MaximumHealthOverride = 5 };
        var m = new Monster(spawn, def, map, NullDropGenerator.Instance, new BasicMonsterIntelligence(), game.PlugInManager, pool);
        m.Initialize();
        await map.AddAsync(m).ConfigureAwait(false);
        m.OnSpawn();
        var leased = await pool.GetAsync().ConfigureAwait(false);
        var path = m.WalkToAsync(new Point(20, 20)).AsTask();
        Assert.That(path.IsCompleted, Is.False);
        await m.MoveAsync(new(90, 90)).ConfigureAwait(false);
        pool.Return(leased);
        Assert.That(await path.ConfigureAwait(false), Is.False);
        Assert.That(m.Position, Is.EqualTo(new Point(90, 90)));
        Assert.That(m.IsWalking, Is.False);
        await m.DisposeAsync().ConfigureAwait(false);
        (game as IDisposable)?.Dispose();
    }

    [Test]
    public async Task HundredThousandMixedCombatAndTeleportRequestsAsync()
    {
        var game = GameContextTestHelper.CreateGameContext();
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var def = new MonsterDefinition { ObjectKind = NpcObjectKind.Monster, AttackDelay = TimeSpan.FromSeconds(2), RespawnDelay = TimeSpan.FromMilliseconds(2), ViewRange = 12, AttackRange = 1 };
        var fighters = Enumerable.Range(0, 8).Select(i => new SpatialLoadBenchmark.Fighter(map, new((byte)(40 + i), 40), 8)).ToArray();
        var monsters = new Monster[24];
        int deaths = 0;
        foreach (var viewer in fighters) { await map.AddAsync(viewer).ConfigureAwait(false); }
        for (int i = 0; i < monsters.Length; i++)
        {
            var spawn = new MonsterSpawnArea { MonsterDefinition = def, GameMap = map.Definition, X1 = 40, X2 = 40, Y1 = 40, Y2 = 40, MaximumHealthOverride = 5, SpawnTrigger = SpawnTrigger.Automatic };
            var m = monsters[i] = new Monster(spawn, def, map, NullDropGenerator.Instance, new BasicMonsterIntelligence(), game.PlugInManager, game.PathFinderPool);
            m.Died += (_, _) => Interlocked.Increment(ref deaths);
            m.Initialize();
            await map.AddAsync(m).ConfigureAwait(false);
            m.OnSpawn();
        }

        var tasks = Enumerable.Range(0, 16).Select(i => Task.Run(async () =>
        {
            var rand = new Random(2001 + i);
            for (int j = 0; j < 6250; j++)
            {
                var f = fighters[rand.Next(fighters.Length)];
                var m = monsters[rand.Next(monsters.Length)];
                var point = new Point((byte)(36 + rand.Next(24)), (byte)(36 + rand.Next(24)));
                switch (j % 4)
                {
                    case 0: await m.ReflectDamageAsync(f, 9).ConfigureAwait(false); break;
                    case 1: await m.MoveAsync(point).ConfigureAwait(false); break;
                    case 2: await map.MoveAsync(f, point, f.MoveLock, MoveType.Teleport).ConfigureAwait(false); break;
                    default: _ = map.GetAttackablesInRange(point, 8); break;
                }
            }
        }));
        await Task.WhenAll(tasks).WaitAsync(TimeSpan.FromMinutes(2)).ConfigureAwait(false);
        for (int i = 0; i < 500 && monsters.Any(m => !m.IsAlive); i++) { await Task.Delay(5).ConfigureAwait(false); }
        Assert.That(deaths, Is.GreaterThan(monsters.Length));
        Assert.That(monsters.All(m => m.IsAlive), Is.True);
        foreach (var m in monsters)
        {
            await m.MoveAsync(new(40, 40)).ConfigureAwait(false);
        }

        foreach (var f in fighters) { await map.MoveAsync(f, new(40, 40), f.MoveLock, MoveType.Teleport).ConfigureAwait(false); }
        foreach (var m in monsters)
        {
            Assert.That(m.NewBucket!.Count(x => ReferenceEquals(m, x)), Is.EqualTo(1));
            Assert.That(m.Observers.SetEquals(fighters), Is.True);
        }

        foreach (var f in fighters) { await map.RemoveAsync(f).ConfigureAwait(false); }
        await map.AiScheduler.StopAsync().ConfigureAwait(false);
        foreach (var m in monsters)
        {
            Assert.That(m.Observers, Is.Empty);
            await m.DisposeAsync().ConfigureAwait(false);
        }

        TestContext.Progress.WriteLine($"MIXED requests=100000 deathEvents={deaths} survivingRespawns={monsters.Length} finalEdges={monsters.Length * fighters.Length} missingEdges=0");
        (game as IDisposable)?.Dispose();
    }

    private sealed class CapturingTraceListener(TaskCompletionSource<string> captured) : System.Diagnostics.TraceListener
    {
        public override void Write(string? message)
        {
            if (message is not null && message.Contains("Map AI scheduler stop failed", StringComparison.Ordinal))
            {
                captured.TrySetResult(message);
            }
        }

        public override void WriteLine(string? message) => this.Write(message);
    }

    /// <summary>Verifies cross-map summon transfer drains in-flight old-map AI ticks before new-map ticks start.</summary>
    [Test]
    public async Task CrossMapSummonTransferDrainsOldMapBeforeNewMapTicksAsync()
    {
        var game = GameContextTestHelper.CreateGameContext();
        var mapA = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var mapB = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var fighterA = new SpatialLoadBenchmark.Fighter(mapA, new(40, 40), 8);
        var fighterB = new SpatialLoadBenchmark.Fighter(mapB, new(40, 40), 8);
        var def = new MonsterDefinition
        {
            ObjectKind = NpcObjectKind.Monster,
            AttackDelay = TimeSpan.FromMilliseconds(5),
            ViewRange = 12,
            AttackRange = 3,
        };
        var spawn = new MonsterSpawnArea
        {
            MonsterDefinition = def,
            GameMap = mapA.Definition,
            X1 = 40,
            X2 = 40,
            Y1 = 40,
            Y2 = 40,
            MaximumHealthOverride = 100,
        };
        var ai = new CrossMapTrackingAi(mapA, mapB);
        var summon = new Monster(
            spawn, def, mapA, NullDropGenerator.Instance, ai, game.PlugInManager, game.PathFinderPool);
        summon.Initialize();
        var playerSummon = new PlayerSummon(null!);
        typeof(PlayerSummon).GetProperty(nameof(PlayerSummon.Current))!
            .SetValue(playerSummon, ((Monster, INpcIntelligence)?)(summon, ai));

        await mapA.AddAsync(summon).ConfigureAwait(false);
        summon.OnSpawn();
        await mapA.AddAsync(fighterA).ConfigureAwait(false);
        await ai.EnteredMapA.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // Removing the owner first triggers synchronous Pause() via OnLastCombatObserverRemoved;
        // RemoveFromMapAsync must still wait for the in-flight MapA tick to drain.
        await mapA.RemoveAsync(fighterA).ConfigureAwait(false);
        var removeTask = playerSummon.RemoveFromMapAsync(mapA).AsTask();
        await Task.Delay(25).ConfigureAwait(false);
        Assert.That(removeTask.IsCompleted, Is.False);

        ai.ReleaseMapA.TrySetResult();
        await removeTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        ai.MarkRemovedFromMapA();

        await mapB.AddAsync(fighterB).ConfigureAwait(false);
        await playerSummon.AddToMapAsync(mapB).ConfigureAwait(false);
        await ai.EnteredMapB.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(ai.MapATickWasCancelled, Is.True);
        Assert.That(ai.MapATicksAfterRemove, Is.Zero);
        Assert.That(ai.OverlapCount, Is.Zero);
        Assert.That(ai.MapBTicks, Is.GreaterThanOrEqualTo(1));

        await mapA.AiScheduler.StopAsync().ConfigureAwait(false);
        await mapB.AiScheduler.StopAsync().ConfigureAwait(false);
        await summon.DisposeAsync().ConfigureAwait(false);
        (game as IDisposable)?.Dispose();
    }

    /// <summary>Verifies stale map replacement on Start and non-deadlocking reentrant StopAsync.</summary>
    [Test]
    public async Task AiScheduleBindingReplacesStaleMapAndHandlesReentrantStopAsync()
    {
        var mapA = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var mapB = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var def = new MonsterDefinition { AttackDelay = TimeSpan.FromMilliseconds(5) };
        var npc = new NonPlayerCharacter(new(), def, mapA) { Id = 1 };

        var mapATick = new TaskCompletionSource<CancellationToken>(TaskCreationOptions.RunContinuationsAsynchronously);
        var mapBTick = new TaskCompletionSource<CancellationToken>(TaskCreationOptions.RunContinuationsAsynchronously);
        CancellationToken mapAToken = default;
        var binding = new AiScheduleBinding(token =>
        {
            if (mapATick.TrySetResult(token))
            {
                mapAToken = token;
            }
            else if (mapAToken != default && token != mapAToken)
            {
                mapBTick.TrySetResult(token);
            }

            return ValueTask.CompletedTask;
        });

        binding.Start(npc);
        var initialToken = await mapATick.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        npc.CurrentMap = mapB;
        binding.Start(npc);
        var mapBToken = await mapBTick.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(initialToken.IsCancellationRequested, Is.True);
        Assert.That(mapBToken.IsCancellationRequested, Is.False);
        await binding.StopAsync(permanently: true).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(mapBToken.IsCancellationRequested, Is.True);

        var reentrantDone = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
        int reentrantCalls = 0;
        AiScheduleBinding? reentrantBinding = null;
        reentrantBinding = new AiScheduleBinding(async token =>
        {
            Interlocked.Increment(ref reentrantCalls);
            await reentrantBinding!.StopAsync().ConfigureAwait(false);
            reentrantDone.TrySetResult(token.IsCancellationRequested);
        });

        reentrantBinding.Start(npc);
        bool cancelled = await reentrantDone.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await Task.Delay(25).ConfigureAwait(false);
        Assert.That(cancelled, Is.True);
        Assert.That(reentrantCalls, Is.EqualTo(1));

        await mapA.AiScheduler.StopAsync().ConfigureAwait(false);
        await mapB.AiScheduler.StopAsync().ConfigureAwait(false);
    }

    private sealed class CrossMapTrackingAi(GameMap mapA, GameMap mapB) : BasicMonsterIntelligence
    {
        private int _inFlight;
        private int _removedFromMapA;
        private int _mapATicksAfterRemove;
        private int _mapBTicks;
        private int _overlapCount;

        internal TaskCompletionSource EnteredMapA { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        internal TaskCompletionSource ReleaseMapA { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        internal TaskCompletionSource EnteredMapB { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        internal bool MapATickWasCancelled { get; private set; }

        internal int MapATicksAfterRemove => Volatile.Read(ref this._mapATicksAfterRemove);

        internal int MapBTicks => Volatile.Read(ref this._mapBTicks);

        internal int OverlapCount => Volatile.Read(ref this._overlapCount);

        internal void MarkRemovedFromMapA() => Volatile.Write(ref this._removedFromMapA, 1);

        protected override async ValueTask<bool> CanAttackAsync()
        {
            if (Interlocked.Increment(ref this._inFlight) > 1)
            {
                Interlocked.Increment(ref this._overlapCount);
            }

            try
            {
                if (ReferenceEquals(this.Monster.CurrentMap, mapA))
                {
                    if (Volatile.Read(ref this._removedFromMapA) == 1)
                    {
                        Interlocked.Increment(ref this._mapATicksAfterRemove);
                    }

                    this.EnteredMapA.TrySetResult();
                    await this.ReleaseMapA.Task.ConfigureAwait(false);
                    this.MapATickWasCancelled = this.TickCancellation.IsCancellationRequested;
                }
                else if (ReferenceEquals(this.Monster.CurrentMap, mapB))
                {
                    Interlocked.Increment(ref this._mapBTicks);
                    this.EnteredMapB.TrySetResult();
                }

                return false;
            }
            finally
            {
                Interlocked.Decrement(ref this._inFlight);
            }
        }
    }

    /// <summary>Verifies every respawn CTS is deterministically disposed across kill/cancel and respawn cycles.</summary>
    [Test]
    public async Task RespawnCancellationSourcesAreDisposedAcrossKillCancelAndRespawnCyclesAsync()
    {
        var ctsField = typeof(AttackableNpcBase).GetField(
            "_respawnCancellation",
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!;
        var game = GameContextTestHelper.CreateGameContext();
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var fighter = new SpatialLoadBenchmark.Fighter(map, new(40, 40), 8);
        var def = new MonsterDefinition
        {
            ObjectKind = NpcObjectKind.Monster,
            AttackDelay = TimeSpan.FromSeconds(5),
            RespawnDelay = TimeSpan.FromSeconds(30),
            ViewRange = 12,
            AttackRange = 1,
        };
        var monster = CreateRespawnTestMonster(game, map, def);
        monster.Initialize();
        await map.AddAsync(monster).ConfigureAwait(false);
        await map.AddAsync(fighter).ConfigureAwait(false);

        var captured = new List<CancellationTokenSource>(120);
        for (int cycle = 0; cycle < 100; cycle++)
        {
            await monster.ReflectDamageAsync(fighter, 99).ConfigureAwait(false);
            Assert.That(monster.IsAlive, Is.False);
            var cts = (CancellationTokenSource?)ctsField.GetValue(monster);
            Assert.That(cts, Is.Not.Null);
            captured.Add(cts!);
            monster.CancelRespawn();
            await map.InitRespawnAsync(monster).ConfigureAwait(false);
            monster.Initialize();
            await map.AddAsync(monster).ConfigureAwait(false);
        }

        def.RespawnDelay = TimeSpan.FromMilliseconds(15);
        for (int cycle = 0; cycle < 20; cycle++)
        {
            await monster.ReflectDamageAsync(fighter, 99).ConfigureAwait(false);
            if (ctsField.GetValue(monster) is CancellationTokenSource cts)
            {
                captured.Add(cts);
            }

            for (int wait = 0; (!monster.IsAlive || ctsField.GetValue(monster) is not null) && wait < 200; wait++)
            {
                await Task.Delay(5).ConfigureAwait(false);
            }

            Assert.That(monster.IsAlive, Is.True);
            Assert.That(ctsField.GetValue(monster), Is.Null);
        }

        await Task.Delay(30).ConfigureAwait(false);
        foreach (var cts in captured)
        {
            Assert.Throws<ObjectDisposedException>(() => _ = cts.Token);
        }

        await map.RemoveAsync(monster).ConfigureAwait(false);
        await monster.DisposeAsync().ConfigureAwait(false);
        await map.RemoveAsync(fighter).ConfigureAwait(false);
        (game as IDisposable)?.Dispose();
    }

    /// <summary>Races ScheduleRespawn against GameMap.RemoveAsync, CancelRespawn, and Dispose without leaks or ODE.</summary>
    [Test]
    public async Task ConcurrentScheduleRespawnRemoveAndDisposeNeverLeaksOrThrowsAsync()
    {
        var ctsField = typeof(AttackableNpcBase).GetField(
            "_respawnCancellation",
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!;
        var game = GameContextTestHelper.CreateGameContext();
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var fighter = new SpatialLoadBenchmark.Fighter(map, new(40, 40), 8);
        await map.AddAsync(fighter).ConfigureAwait(false);

        var def = new MonsterDefinition
        {
            ObjectKind = NpcObjectKind.Monster,
            AttackDelay = TimeSpan.FromSeconds(5),
            RespawnDelay = TimeSpan.FromMilliseconds(10),
            ViewRange = 12,
            AttackRange = 1,
        };
        var captured = new List<CancellationTokenSource>(200);
        for (int iteration = 0; iteration < 200; iteration++)
        {
            var monster = CreateRespawnTestMonster(game, map, def);
            monster.Initialize();
            await map.AddAsync(monster).ConfigureAwait(false);
            var id = monster.Id;

            using var gate = new ManualResetEventSlim(false);
            var killTask = Task.Run(async () =>
            {
                gate.Wait();
                await monster.ReflectDamageAsync(fighter, 99).ConfigureAwait(false);
            });
            var removeTask = Task.Run(async () =>
            {
                gate.Wait();
                await map.RemoveAsync(monster).ConfigureAwait(false);
                if ((iteration & 1) == 0)
                {
                    await monster.DisposeAsync().ConfigureAwait(false);
                }
                else
                {
                    monster.Dispose();
                }
            });
            var cancelTask = Task.Run(() =>
            {
                gate.Wait();
                if (ctsField.GetValue(monster) is CancellationTokenSource cts)
                {
                    lock (captured) { captured.Add(cts); }
                }

                monster.CancelRespawn();
            });

            gate.Set();
            await Task.WhenAll(killTask, removeTask, cancelTask).WaitAsync(TimeSpan.FromSeconds(10)).ConfigureAwait(false);
            Assert.That(ctsField.GetValue(monster), Is.Null);
            Assert.That(map.GetObject(id), Is.Null);
            Assert.That(monster.NewBucket, Is.Null);
        }

        await Task.Delay(40).ConfigureAwait(false);
        foreach (var cts in captured)
        {
            Assert.Throws<ObjectDisposedException>(() => _ = cts.Token);
        }

        await map.RemoveAsync(fighter).ConfigureAwait(false);
        (game as IDisposable)?.Dispose();
    }

    private static Monster CreateRespawnTestMonster(IGameContext game, GameMap map, MonsterDefinition def)
    {
        var spawn = new MonsterSpawnArea
        {
            MonsterDefinition = def,
            GameMap = map.Definition,
            X1 = 40,
            X2 = 40,
            Y1 = 40,
            Y2 = 40,
            MaximumHealthOverride = 5,
            SpawnTrigger = SpawnTrigger.Automatic,
        };
        return new Monster(
            spawn,
            def,
            map,
            NullDropGenerator.Instance,
            new NullMonsterIntelligence(),
            game.PlugInManager,
            game.PathFinderPool);
    }

    /// <summary>Verifies trap ticks run on MapAiScheduler, survive sync throws, honor cancellation, and invalidate target cache.</summary>
    [Test]
    public async Task TrapTicksRunOnMapAiSchedulerHonorCancellationAndSurviveSyncThrowAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var def = new MonsterDefinition { ObjectKind = NpcObjectKind.Trap, AttackDelay = TimeSpan.FromMilliseconds(5) };
        var spawn = new MonsterSpawnArea { MonsterDefinition = def, GameMap = map.Definition, X1 = 40, X2 = 40, Y1 = 40, Y2 = 40 };
        var ai = new ProbeTrapIntelligence(map) { ThrowOnFirstTick = true, HoldOnSecondTick = true };
        var trap = new Trap(spawn, def, map, ai);
        trap.Initialize();
        await map.AddAsync(trap).ConfigureAwait(false);

        Assert.That(ai.ReadPossibleTargets(), Is.Empty);
        var fighter = new SpatialLoadBenchmark.Fighter(map, new(40, 40), 8);
        await map.AddAsync(fighter).ConfigureAwait(false);

        await ai.SecondTickEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(ai.TickCount, Is.EqualTo(2));
        Assert.That(ai.ReadPossibleTargets(), Is.EqualTo(new IAttackable[] { fighter }));
        Assert.That(await ai.ReadPossibleTargetsAsync().ConfigureAwait(false), Is.EqualTo(new IAttackable[] { fighter }));

        await map.RemoveAsync(fighter).ConfigureAwait(false);
        Assert.That(ai.TickCancellation.IsCancellationRequested, Is.True);
        Assert.That(ai.ReadPossibleTargets(), Is.Empty);
        Assert.That(await ai.ReadPossibleTargetsAsync().ConfigureAwait(false), Is.Empty);

        ai.ResumeSecondTick.TrySetResult();
        await Task.Delay(25).ConfigureAwait(false);
        Assert.That(ai.TickCount, Is.EqualTo(2));
        Assert.That(ai.ObservedCancellationOnSecondTick, Is.True);

        await map.AiScheduler.StopAsync().ConfigureAwait(false);
        await trap.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>Verifies 5-round A/B allocation reduction for TrapIntelligenceBase tick and PossibleTargets.</summary>
    [Test]
    public async Task TrapTickAndPossibleTargetsAllocateFewerBytesAcrossFiveRoundsAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var def = new MonsterDefinition { ObjectKind = NpcObjectKind.Trap, AttackDelay = TimeSpan.FromMinutes(5) };
        var spawn = new MonsterSpawnArea { MonsterDefinition = def, GameMap = map.Definition, X1 = 40, X2 = 40, Y1 = 40, Y2 = 40 };
        var ai = new ProbeTrapIntelligence(map);
        var trap = new Trap(spawn, def, map, ai);
        trap.Initialize();
        await map.AddAsync(trap).ConfigureAwait(false);

        var fighters = Enumerable.Range(0, 4)
            .Select(i => new SpatialLoadBenchmark.Fighter(map, new((byte)(40 + i), 40), 8))
            .ToArray();
        foreach (var fighter in fighters)
        {
            await map.AddAsync(fighter).ConfigureAwait(false);
        }

        Func<CancellationToken, ValueTask> legacyTick = async token =>
        {
            _ = token;
            await ai.InvokeTickAsync().ConfigureAwait(false);
        };
        Func<CancellationToken, ValueTask> directTick = ai.InvokeTickDirectAsync;

        // Warm up JIT and snapshot cache before measuring.
        _ = ai.ReadPossibleTargets();
        _ = await ai.ReadPossibleTargetsAsync().ConfigureAwait(false);
        await legacyTick(CancellationToken.None).ConfigureAwait(false);
        await directTick(CancellationToken.None).ConfigureAwait(false);

        const int rounds = 5;
        const int iterations = 2000;
        long totalLegacyBytes = 0;
        long totalOptimizedBytes = 0;

        for (int round = 1; round <= rounds; round++)
        {
            long legacyBytes = await MeasureLegacyTrapCallsAsync(trap, legacyTick, iterations).ConfigureAwait(false);
            long optimizedBytes = await MeasureOptimizedTrapCallsAsync(ai, directTick, iterations).ConfigureAwait(false);
            totalLegacyBytes += legacyBytes;
            totalOptimizedBytes += optimizedBytes;

            TestContext.Progress.WriteLine(
                $"TRAP_ALLOC round={round} legacyB={(double)legacyBytes / iterations:F1}/call "
                + $"optimizedB={(double)optimizedBytes / iterations:F1}/call");
            Assert.That(optimizedBytes, Is.LessThan(legacyBytes), $"Round {round} should allocate fewer bytes.");
        }

        Assert.That(totalOptimizedBytes * 10, Is.LessThan(totalLegacyBytes));
        await map.AiScheduler.StopAsync().ConfigureAwait(false);
        await trap.DisposeAsync().ConfigureAwait(false);
    }

    private static async Task<long> MeasureLegacyTrapCallsAsync(
        Trap trap,
        Func<CancellationToken, ValueTask> legacyTick,
        int iterations)
    {
        long start = GC.GetAllocatedBytesForCurrentThread();
        for (int i = 0; i < iterations; i++)
        {
            using (trap.ObserverLock.ReaderLock())
            {
                _ = trap.Observers.OfType<IAttackable>().ToArray();
            }

            await legacyTick(CancellationToken.None).ConfigureAwait(false);
        }

        return GC.GetAllocatedBytesForCurrentThread() - start;
    }

    private static async Task<long> MeasureOptimizedTrapCallsAsync(
        ProbeTrapIntelligence ai,
        Func<CancellationToken, ValueTask> directTick,
        int iterations)
    {
        long start = GC.GetAllocatedBytesForCurrentThread();
        for (int i = 0; i < iterations; i++)
        {
            _ = ai.ReadPossibleTargets();
            _ = await ai.ReadPossibleTargetsAsync().ConfigureAwait(false);
            await directTick(CancellationToken.None).ConfigureAwait(false);
        }

        return GC.GetAllocatedBytesForCurrentThread() - start;
    }

    private sealed class ProbeTrapIntelligence : TrapIntelligenceBase
    {
        private int _tickCount;

        internal ProbeTrapIntelligence(GameMap map)
            : base(map)
        {
        }

        internal bool ThrowOnFirstTick { get; init; }

        internal bool HoldOnSecondTick { get; init; }

        internal int TickCount => Volatile.Read(ref this._tickCount);

        internal bool ObservedCancellationOnSecondTick { get; private set; }

        internal TaskCompletionSource SecondTickEntered { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        internal TaskCompletionSource ResumeSecondTick { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        internal IEnumerable<IAttackable> ReadPossibleTargets() => this.PossibleTargets;

        internal ValueTask<IReadOnlyList<IAttackable>> ReadPossibleTargetsAsync() => this.GetPossibleTargetsAsync();

        internal ValueTask InvokeTickAsync() => this.TickAsync();

        internal ValueTask InvokeTickDirectAsync(CancellationToken token)
        {
            _ = token;
            return this.TickAsync();
        }

        protected override ValueTask TickAsync()
        {
            int count = Interlocked.Increment(ref this._tickCount);
            if (count == 1 && this.ThrowOnFirstTick)
            {
                throw new InvalidOperationException("Simulated synchronous trap tick failure.");
            }

            if (count == 2 && this.HoldOnSecondTick)
            {
                return this.HoldSecondTickAsync();
            }

            return ValueTask.CompletedTask;
        }

        private async ValueTask HoldSecondTickAsync()
        {
            this.SecondTickEntered.TrySetResult();
            await this.ResumeSecondTick.Task.ConfigureAwait(false);
            this.ObservedCancellationOnSecondTick = this.TickCancellation.IsCancellationRequested;
        }
    }

    [Test]
    public async Task CachedObserverSnapshotCompletesSynchronouslyAndTracksCombatObserversAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var npc = new NonPlayerCharacter(new(), new(), map) { Position = new(24, 24) };

        Assert.That(npc.HasCombatObservers, Is.False);
        var initialFetch = npc.GetObserversAsync();
        Assert.That(initialFetch.IsCompletedSuccessfully, Is.True);
        Assert.That(await initialFetch.ConfigureAwait(false), Is.Empty);

        var passive = new PassiveObserver();
        await npc.AddObserverAsync(passive).ConfigureAwait(false);
        Assert.That(npc.HasCombatObservers, Is.False);

        var firstSnapshot = await npc.GetObserversAsync().ConfigureAwait(false);
        Assert.That(firstSnapshot, Is.EqualTo(new IWorldObserver[] { passive }));

        var cachedFetch = npc.GetObserversAsync();
        Assert.That(cachedFetch.IsCompletedSuccessfully, Is.True);
        Assert.That(await cachedFetch.ConfigureAwait(false), Is.SameAs(firstSnapshot));

        var fighter = new SpatialLoadBenchmark.Fighter(map, new(24, 24), 8);
        await npc.AddObserverAsync(fighter).ConfigureAwait(false);
        Assert.That(npc.HasCombatObservers, Is.True);

        var combatSnapshot = await npc.GetObserversAsync().ConfigureAwait(false);
        Assert.That(combatSnapshot, Is.EquivalentTo(new IWorldObserver[] { passive, fighter }));
        var cachedCombatFetch = npc.GetObserversAsync();
        Assert.That(cachedCombatFetch.IsCompletedSuccessfully, Is.True);
        Assert.That(await cachedCombatFetch.ConfigureAwait(false), Is.SameAs(combatSnapshot));

        await npc.RemoveObserverAsync(fighter).ConfigureAwait(false);
        Assert.That(npc.HasCombatObservers, Is.False);
        await npc.RemoveObserverAsync(passive).ConfigureAwait(false);
        var emptyAfterRemove = npc.GetObserversAsync();
        Assert.That(emptyAfterRemove.IsCompletedSuccessfully, Is.True);
        Assert.That(await emptyAfterRemove.ConfigureAwait(false), Is.Empty);
    }

    [Test]
    public async Task BasicMonsterIntelligencePreservesSelectionOverridesAndSameSeedMovementAsync()
    {
        var game = GameContextTestHelper.CreateGameContext();
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var def = new MonsterDefinition
        {
            ObjectKind = NpcObjectKind.Monster,
            AttackDelay = TimeSpan.FromMinutes(1),
            ViewRange = 12,
            AttackRange = 1,
            MoveRange = 3,
        };
        var spawn = new MonsterSpawnArea
        {
            MonsterDefinition = def,
            GameMap = map.Definition,
            X1 = 40,
            X2 = 40,
            Y1 = 40,
            Y2 = 40,
            MaximumHealthOverride = 10,
        };

        var ai = new InspectableAi();
        var monster = new Monster(spawn, def, map, NullDropGenerator.Instance, ai, game.PlugInManager, game.PathFinderPool);
        monster.Initialize();
        await map.AddAsync(monster).ConfigureAwait(false);
        monster.OnSpawn();

        var far = new SpatialLoadBenchmark.Fighter(map, new(46, 40), 8);
        var near = new SpatialLoadBenchmark.Fighter(map, new(42, 40), 8);
        var teleporting = new SpatialLoadBenchmark.Fighter(map, new(41, 40), 8) { IsTeleporting = true };
        await map.AddAsync(far).ConfigureAwait(false);
        await map.AddAsync(near).ConfigureAwait(false);
        await map.AddAsync(teleporting).ConfigureAwait(false);

        Assert.That(await ai.InvokeSearchAsync().ConfigureAwait(false), Is.SameAs(near));
        near.IsTeleporting = true;
        Assert.That(await ai.InvokeSearchAsync().ConfigureAwait(false), Is.SameAs(far));

        // Verify subclass SearchNextTargetAsync override is still invoked by TickAsync.
        var overrideAi = new OverrideSearchAi(far);
        var overrideMonster = new Monster(
            spawn, def, map, NullDropGenerator.Instance, overrideAi, game.PlugInManager, game.PathFinderPool);
        overrideMonster.Initialize();
        await map.AddAsync(overrideMonster).ConfigureAwait(false);
        overrideMonster.OnSpawn();
        using var cts = new CancellationTokenSource();
        await InvokeTickAsync(overrideAi, cts.Token).ConfigureAwait(false);
        Assert.That(overrideAi.SearchCalls, Is.EqualTo(1));
        Assert.That(overrideAi.ObservedToken, Is.EqualTo(cts.Token));

        // Verify same-seed idle movement determinism when observed by an ineligible attacker.
        var firstPos = await RunSeededIdleTickAsync(game, def, spawn, 12345).ConfigureAwait(false);
        var secondPos = await RunSeededIdleTickAsync(game, def, spawn, 12345).ConfigureAwait(false);
        Assert.That(secondPos, Is.EqualTo(firstPos));

        await overrideMonster.DisposeAsync().ConfigureAwait(false);
        await monster.DisposeAsync().ConfigureAwait(false);
        (game as IDisposable)?.Dispose();
    }

    private static async ValueTask<Point> RunSeededIdleTickAsync(
        IGameContext game,
        MonsterDefinition def,
        MonsterSpawnArea spawn,
        int seed)
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var ai = new BasicMonsterIntelligence();
        var monster = new Monster(spawn, def, map, NullDropGenerator.Instance, ai, game.PlugInManager, game.PathFinderPool);
        monster.Initialize();
        await map.AddAsync(monster).ConfigureAwait(false);
        monster.OnSpawn();
        var observer = new SpatialLoadBenchmark.Fighter(map, new(42, 40), 8) { IsTeleporting = true };
        await map.AddAsync(observer).ConfigureAwait(false);

        var randField = typeof(Rand).GetField(
            "_randomInstance",
            System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic)!;
        var previousRand = randField.GetValue(null);
        randField.SetValue(null, new Random(seed));
        try
        {
            await InvokeTickAsync(ai, CancellationToken.None).ConfigureAwait(false);
        }
        finally
        {
            randField.SetValue(null, previousRand);
        }

        var walkTarget = monster.WalkTarget;
        await monster.DisposeAsync().ConfigureAwait(false);
        return walkTarget;
    }

    private static ValueTask InvokeTickAsync(BasicMonsterIntelligence ai, CancellationToken token)
    {
        var tickMethod = typeof(BasicMonsterIntelligence).GetMethod(
            "TickAsync",
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!;
        return (ValueTask)tickMethod.Invoke(ai, [token])!;
    }

    private sealed class PassiveObserver : IWorldObserver
    {
        public ILogger Logger => Microsoft.Extensions.Logging.Abstractions.NullLogger.Instance;
        public ICustomPlugInContainer<MUnique.OpenMU.GameLogic.Views.IViewPlugIn> ViewPlugIns
            => throw new NotSupportedException();
    }

    private sealed class InspectableAi : BasicMonsterIntelligence
    {
        internal ValueTask<IAttackable?> InvokeSearchAsync() => this.SearchNextTargetAsync();
    }

    private sealed class OverrideSearchAi(IAttackable chosen) : BasicMonsterIntelligence
    {
        internal int SearchCalls { get; private set; }
        internal CancellationToken ObservedToken { get; private set; }

        protected override ValueTask<IAttackable?> SearchNextTargetAsync()
        {
            this.SearchCalls++;
            this.ObservedToken = this.TickCancellation;
            return new ValueTask<IAttackable?>(chosen);
        }
    }

    /// <summary>Verifies concurrent Stop() waits for an active CancelAsync callback and CTS disposal.</summary>
    [Test]
    public async Task ConcurrentRegistrationStopWaitsForSlowCancellationCallbackAndDisposesCtsAsync()
    {
        var sourceField = typeof(MapAiScheduler.Registration).GetField(
            "_source",
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!;
        var scheduler = new MapAiScheduler();
        var reg = scheduler.Schedule(3, TimeSpan.FromHours(1), static _ => ValueTask.CompletedTask);
        var source = (CancellationTokenSource)sourceField.GetValue(reg)!;
        using var callbackEntered = new ManualResetEventSlim(false);
        using var releaseCallback = new ManualResetEventSlim(false);
        using var callback = reg.Token.Register(() =>
        {
            callbackEntered.Set();
            releaseCallback.Wait(TimeSpan.FromSeconds(5));
        });

        try
        {
            var firstStop = Task.Run(() => reg.Stop());
            Assert.That(callbackEntered.Wait(TimeSpan.FromSeconds(5)), Is.True);

            var secondStop = reg.Stop();
            Assert.That(secondStop.IsCompleted, Is.False);

            releaseCallback.Set();
            await Task.WhenAll(firstStop, secondStop).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.Throws<ObjectDisposedException>(() => _ = source.Token);
        }
        finally
        {
            releaseCallback.Set();
            await scheduler.StopAsync().ConfigureAwait(false);
        }
    }

    /// <summary>Verifies a detached Task.Run from an AiScheduleBinding tick still drains subsequent ticks on StopAsync.</summary>
    [Test]
    public async Task AiScheduleBindingDetachedTaskRunDrainsSubsequentTickOnStopAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var def = new MonsterDefinition { AttackDelay = TimeSpan.FromMilliseconds(2) };
        var npc = new NonPlayerCharacter(new(), def, map) { Id = 2 };
        var tick2Entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseTick2 = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var triggerStop = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var stopResult = new TaskCompletionSource<Task>(TaskCreationOptions.RunContinuationsAsynchronously);
        int calls = 0;

        AiScheduleBinding? binding = null;
        binding = new AiScheduleBinding(async token =>
        {
            _ = token;
            int call = Interlocked.Increment(ref calls);
            if (call == 1)
            {
                _ = Task.Run(async () =>
                {
                    await triggerStop.Task.ConfigureAwait(false);
                    stopResult.TrySetResult(binding!.StopAsync());
                });
                return;
            }

            tick2Entered.TrySetResult();
            await releaseTick2.Task.ConfigureAwait(false);
        });

        try
        {
            binding.Start(npc);
            await tick2Entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            triggerStop.TrySetResult();
            var stopTask = await stopResult.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

            Assert.That(stopTask.IsCompleted, Is.False);
            releaseTick2.TrySetResult();
            await stopTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        }
        finally
        {
            releaseTick2.TrySetResult();
            triggerStop.TrySetResult();
            await map.AiScheduler.StopAsync().ConfigureAwait(false);
        }
    }

    private sealed class HeldAi : BasicMonsterIntelligence
    {
        internal bool HasTarget => this.CurrentTarget is not null;
        internal TaskCompletionSource Started { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
        internal TaskCompletionSource Resume { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
        protected override async ValueTask<bool> CanAttackAsync()
        {
            this.Started.TrySetResult();
            await this.Resume.Task.ConfigureAwait(false);
            return true;
        }
    }

    private static int Oracle(byte[,] grid, Point start, Point end, bool safe, bool diagonals)
    {
        var cost = new Dictionary<Point, int> { [start] = 0 };
        var q = new PriorityQueue<Point, int>();
        q.Enqueue(start, 0);
        while (q.TryDequeue(out var cur, out var d))
        {
            if (cost[cur] != d) { continue; }
            if (cur == end) { return d; }
            for (int dx = -1; dx <= 1; dx++)
            {
                for (int dy = -1; dy <= 1; dy++)
                {
                    if (dx == 0 && dy == 0 || !diagonals && dx != 0 && dy != 0) { continue; }
                    int x = cur.X + dx, y = cur.Y + dy;
                    if ((uint)x >= grid.GetLength(0) || (uint)y >= grid.GetLength(1)) { continue; }
                    int tile = grid[x, y], weight = tile & 127;
                    if (weight == 0 || !safe && tile >= 128) { continue; }
                    var next = new Point((byte)x, (byte)y);
                    int proposed = d + weight;
                    if (cost.TryGetValue(next, out var old) && old <= proposed) { continue; }
                    cost[next] = proposed;
                    q.Enqueue(next, proposed);
                }
            }
        }

        return -1;
    }
}
