// <copyright file="SpatialEngineRaceTests.cs" company="MUnique">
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
