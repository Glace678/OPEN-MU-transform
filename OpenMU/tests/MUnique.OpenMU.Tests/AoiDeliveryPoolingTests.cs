// <copyright file="AoiDeliveryPoolingTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>Verifies pooled AOI delivery correctness, oracle equivalence, reentrancy, and benchmark metrics.</summary>
[TestFixture]
public sealed class AoiDeliveryPoolingTests
{
    /// <summary>Fixed-seed replay comparing pooled AOI visibility against an independent spatial oracle.</summary>
    /// <returns>The asynchronous verification task.</returns>
    [Test]
    public async Task FixedSeedOracleReplayMatchesIndependentSnapshotAsync()
    {
        var scene = new ScopeFanoutScene();
        var secondMap = new GameMap(new GameMapDefinition(), TimeSpan.FromHours(1), 8);
        var players = new RemotePlayer[12];
        var playerLocks = new AsyncLock[players.Length];
        for (int i = 0; i < players.Length; i++)
        {
            (players[i], _) = await scene.PlayerAsync(new((byte)(8 + (i % 4) * 8), (byte)(8 + (i / 4) * 8)));
            playerLocks[i] = new();
        }

        var external = new SpatialLoadBenchmark.Fighter[6];
        for (int i = 0; i < external.Length; i++)
        {
            external[i] = new(scene.Map, new((byte)(8 + i * 6), 16), 8);
            await scene.Map.AddAsync(external[i]).ConfigureAwait(false);
        }

        var npcs = new NonPlayerCharacter[10];
        var npcLocks = new AsyncLock[npcs.Length];
        for (int i = 0; i < npcs.Length; i++)
        {
            npcs[i] = new(new(), new(), scene.Map) { Position = new((byte)(10 + i * 3), 12) };
            npcLocks[i] = new();
            await scene.Map.AddAsync(npcs[i]).ConfigureAwait(false);
        }

        var random = new Random(20260401);
        var onPrimary = new bool[players.Length];
        Array.Fill(onPrimary, true);
        for (int step = 0; step < 300; step++)
        {
            await RunOracleStepAsync(
                random, step, scene.Map, secondMap, players, playerLocks, onPrimary, external, npcs, npcLocks)
                .ConfigureAwait(false);
            if (step % 25 == 24)
            {
                AssertMatchesOracle(players, onPrimary, external, npcs);
            }
        }

        AssertMatchesOracle(players, onPrimary, external, npcs);
    }

    /// <summary>Verifies nested reentrant moves, detached tasks after scope close, and error recovery.</summary>
    /// <returns>The asynchronous verification task.</returns>
    [Test]
    public async Task ReentrantCallbacksAndDetachedTasksPreserveReceiptsAndFifoAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), 8);
        var first = new SpatialLoadBenchmark.Fighter(map, new(8, 8), 8);
        var second = new SpatialLoadBenchmark.Fighter(map, new(64, 64), 8);
        var third = new SpatialLoadBenchmark.Fighter(map, new(120, 120), 8);
        var probe = new NonPlayerCharacter(new(), new(), map) { Position = new(8, 8) };
        var detachedTarget = new NonPlayerCharacter(new(), new(), map) { Position = new(180, 180) };
        var detachedLock = new AsyncLock();
        await map.AddAsync(first).ConfigureAwait(false);
        await map.AddAsync(second).ConfigureAwait(false);
        await map.AddAsync(third).ConfigureAwait(false);
        await map.AddAsync(detachedTarget).ConfigureAwait(false);

        int nestedCompleted = 0;
        var detachedStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseDetached = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        Task? detachedMove = null;

        first.BeforeAdd = async item =>
        {
            if (!ReferenceEquals(item, probe))
            {
                return;
            }

            detachedMove = Task.Run(async () =>
            {
                detachedStarted.TrySetResult();
                await releaseDetached.Task.ConfigureAwait(false);
                await map.MoveAsync(detachedTarget, new(120, 120), detachedLock, MoveType.Teleport)
                    .ConfigureAwait(false);
            });
            await map.MoveAsync(second, new(120, 120), second.MoveLock, MoveType.Teleport).ConfigureAwait(false);
        };

        third.BeforeAdd = item =>
        {
            if (ReferenceEquals(item, second))
            {
                Interlocked.Increment(ref nestedCompleted);
            }

            return ValueTask.CompletedTask;
        };

        await map.AddAsync(probe).AsTask().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(nestedCompleted, Is.EqualTo(1), "Outer add must wait for nested reentrant teleport receipt.");
        Assert.That(third.ObservingBuckets.Contains(second.NewBucket!), Is.True);

        await detachedStarted.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        releaseDetached.TrySetResult();
        await detachedMove!.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(detachedTarget.Observers.Contains(third), Is.True);

        // Verify pooled Completion recovery after a callback exception.
        bool shouldThrow = true;
        int recoveredCalls = 0;
        third.BeforeAdd = item =>
        {
            if (shouldThrow && ReferenceEquals(item, first))
            {
                throw new InvalidOperationException("synthetic callback fault");
            }

            if (ReferenceEquals(item, first))
            {
                Interlocked.Increment(ref recoveredCalls);
            }

            return ValueTask.CompletedTask;
        };

        var fault = Assert.ThrowsAsync<InvalidOperationException>(async () =>
            await map.MoveAsync(first, new(120, 120), first.MoveLock, MoveType.Teleport)
                .AsTask()
                .WaitAsync(TimeSpan.FromSeconds(5))
                .ConfigureAwait(false));
        Assert.That(fault!.Message, Is.EqualTo("synthetic callback fault"));

        shouldThrow = false;
        await map.MoveAsync(first, new(8, 8), first.MoveLock, MoveType.Teleport)
            .AsTask()
            .WaitAsync(TimeSpan.FromSeconds(5))
            .ConfigureAwait(false);
        await map.MoveAsync(first, new(120, 120), first.MoveLock, MoveType.Teleport)
            .AsTask()
            .WaitAsync(TimeSpan.FromSeconds(5))
            .ConfigureAwait(false);
        Assert.That(recoveredCalls, Is.EqualTo(1));
        Assert.That(third.ObservingBuckets.Contains(first.NewBucket!), Is.True);
    }

    /// <summary>Verifies a detached task spawned during delivery 1 cannot hijack delivery 2's active scope.</summary>
    /// <returns>The asynchronous verification task.</returns>
    [Test]
    public async Task DetachedTaskFromEarlierDeliveryCannotHijackSubsequentDeliveryScopeAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), 8);
        var viewer = new SpatialLoadBenchmark.Fighter(map, new(8, 8), 8);
        var other = new SpatialLoadBenchmark.Fighter(map, new(120, 120), 8);
        var detachedNpc = new NonPlayerCharacter(new(), new(), map) { Position = new(180, 180) };
        var probe1 = new NonPlayerCharacter(new(), new(), map) { Position = new(8, 8) };
        var probe2 = new NonPlayerCharacter(new(), new(), map) { Position = new(8, 8) };
        var detachedLock = new AsyncLock();
        await map.AddAsync(viewer).ConfigureAwait(false);
        await map.AddAsync(other).ConfigureAwait(false);
        await map.AddAsync(detachedNpc).ConfigureAwait(false);

        var triggerDetached = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var delivery2Entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseDelivery2 = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var detachedCallbackEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseDetachedCallback = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        Task? detachedMove = null;

        viewer.BeforeAdd = async item =>
        {
            if (ReferenceEquals(item, probe1))
            {
                detachedMove = Task.Run(async () =>
                {
                    await triggerDetached.Task.ConfigureAwait(false);
                    await map.MoveAsync(detachedNpc, new(120, 120), detachedLock, MoveType.Teleport)
                        .ConfigureAwait(false);
                });
                return;
            }

            if (ReferenceEquals(item, probe2))
            {
                delivery2Entered.TrySetResult();
                await releaseDelivery2.Task.ConfigureAwait(false);
            }
        };

        other.BeforeAdd = async item =>
        {
            if (ReferenceEquals(item, detachedNpc))
            {
                detachedCallbackEntered.TrySetResult();
                await releaseDetachedCallback.Task.ConfigureAwait(false);
            }
        };

        try
        {
            await map.AddAsync(probe1).AsTask().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            var delivery2 = map.AddAsync(probe2).AsTask();
            await delivery2Entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

            triggerDetached.TrySetResult();
            await detachedCallbackEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(detachedMove!.IsCompleted, Is.False);

            releaseDelivery2.TrySetResult();
            await delivery2.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(detachedMove.IsCompleted, Is.False);

            releaseDetachedCallback.TrySetResult();
            await detachedMove.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(detachedNpc.Observers.Contains(other), Is.True);
        }
        finally
        {
            triggerDetached.TrySetResult();
            releaseDelivery2.TrySetResult();
            releaseDetachedCallback.TrySetResult();
        }
    }

    /// <summary>Opt-in synthetic player AOI movement benchmark for same-machine A/B evaluation.</summary>
    /// <returns>The asynchronous benchmark run.</returns>
    [Test]
    public async Task SyntheticPlayerMovementBenchmarkAsync()
    {
        if (Environment.GetEnvironmentVariable("OPENMU_AOI_ORACLE_BENCH") != "1")
        {
            Assert.Ignore("Opt-in AOI delivery benchmark; set OPENMU_AOI_ORACLE_BENCH=1 to run.");
        }

        int playerCount = int.TryParse(Environment.GetEnvironmentVariable("OPENMU_AOI_PLAYERS"), out var p)
            ? p
            : 1000;
        int eventCount = int.TryParse(Environment.GetEnvironmentVariable("OPENMU_AOI_EVENTS"), out var e)
            ? e
            : (playerCount >= 1000 ? 1000 : 2000);

        var game = GameContextTestHelper.CreateGameContext();
        game.Configuration.InfoRange = 8;
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromHours(1), 8);
        var players = new BenchPlayer[playerCount];
        var locks = new AsyncLock[playerCount];
        var random = new Random(1337);
        for (int i = 0; i < playerCount; i++)
        {
            // Place players across 2 separated clusters so each move fans out to ~50% of the population.
            byte x = (byte)((i & 1) == 0 ? 40 + (i % 8) : 80 + (i % 8));
            byte y = (byte)(40 + ((i / 8) % 8));
            players[i] = await BenchPlayer.CreateAsync(game, map, new(x, y), i).ConfigureAwait(false);
            locks[i] = new();
        }

        // Warm up JIT and pools.
        for (int i = 0; i < 100; i++)
        {
            await RunBenchEventAsync(map, players, locks, random, i).ConfigureAwait(false);
        }

        GC.Collect(2, GCCollectionMode.Forced, true);
        GC.WaitForPendingFinalizers();
        GC.Collect(2, GCCollectionMode.Forced, true);

        int[] gcBefore = [GC.CollectionCount(0), GC.CollectionCount(1), GC.CollectionCount(2)];
        long allocBefore = GC.GetTotalAllocatedBytes(true);
        var latenciesUs = new double[eventCount];
        long totalFanout = 0;
        double tickToUs = 1_000_000.0 / Stopwatch.Frequency;

        for (int i = 0; i < eventCount; i++)
        {
            int idx = i % playerCount;
            long start = Stopwatch.GetTimestamp();
            await RunBenchEventAsync(map, players, locks, random, idx).ConfigureAwait(false);
            latenciesUs[i] = (Stopwatch.GetTimestamp() - start) * tickToUs;
            totalFanout += players[idx].Observers.Count;
        }

        long allocBytes = GC.GetTotalAllocatedBytes(true) - allocBefore;
        int[] gcDelta =
        [
            GC.CollectionCount(0) - gcBefore[0],
            GC.CollectionCount(1) - gcBefore[1],
            GC.CollectionCount(2) - gcBefore[2],
        ];
        long heapBytes = GC.GetTotalMemory(false);
        Array.Sort(latenciesUs);
        double p50 = latenciesUs[eventCount * 50 / 100];
        double p95 = latenciesUs[eventCount * 95 / 100];
        double p99 = latenciesUs[eventCount * 99 / 100];
        double bytesPerEvent = allocBytes / (double)eventCount;
        double fanoutPerEvent = totalFanout / (double)eventCount;
        TestContext.Progress.WriteLine(
            $"AOI_BENCH players={playerCount} events={eventCount} fanout={fanoutPerEvent:F1} " +
            $"p50={p50:F1}us p95={p95:F1}us p99={p99:F1}us bytesPerEv={bytesPerEvent:F0} " +
            $"heapMB={heapBytes / (1024.0 * 1024.0):F2} GC012={string.Join("/", gcDelta)}");
        Assert.That(fanoutPerEvent, Is.GreaterThan(0));
        (game as IDisposable)?.Dispose();
    }

    private static async Task RunBenchEventAsync(
        GameMap map,
        BenchPlayer[] players,
        AsyncLock[] locks,
        Random random,
        int idx)
    {
        var player = players[idx];
        byte nextX = player.Position.X < 60 ? (byte)(80 + random.Next(8)) : (byte)(40 + random.Next(8));
        byte nextY = (byte)(40 + random.Next(8));
        var moveType = (idx & 3) == 0 ? MoveType.Teleport : MoveType.Instant;
        await map.MoveAsync(player, new(nextX, nextY), locks[idx], moveType).ConfigureAwait(false);
    }

    private static async Task RunOracleStepAsync(
        Random random,
        int step,
        GameMap primary,
        GameMap secondary,
        RemotePlayer[] players,
        AsyncLock[] playerLocks,
        bool[] onPrimary,
        SpatialLoadBenchmark.Fighter[] external,
        NonPlayerCharacter[] npcs,
        AsyncLock[] npcLocks)
    {
        var point = new Point((byte)(8 + random.Next(32)), (byte)(8 + random.Next(32)));
        int action = step % 5;
        if (action == 0)
        {
            int p = random.Next(players.Length);
            var player = players[p];
            var currentMap = onPrimary[p] ? primary : secondary;
            var nextMap = onPrimary[p] ? secondary : primary;
            await currentMap.RemoveAsync(player).ConfigureAwait(false);
            await player.ClearObservingObjectsListAsync().ConfigureAwait(false);
            player.SetCurrentMapSilently(nextMap);
            player.Position = point;
            await nextMap.AddAsync(player).ConfigureAwait(false);
            onPrimary[p] = !onPrimary[p];
            return;
        }

        if (action is 1 or 2)
        {
            int p = random.Next(players.Length);
            var map = onPrimary[p] ? primary : secondary;
            var moveType = action == 1 ? MoveType.Teleport : MoveType.Instant;
            await map.MoveAsync(players[p], point, playerLocks[p], moveType).ConfigureAwait(false);
            return;
        }

        if (action == 3)
        {
            int e = random.Next(external.Length);
            await primary.MoveAsync(external[e], point, external[e].MoveLock, MoveType.Teleport).ConfigureAwait(false);
            return;
        }

        int n = random.Next(npcs.Length);
        await primary.MoveAsync(npcs[n], point, npcLocks[n], MoveType.Instant).ConfigureAwait(false);
    }

    private static void AssertMatchesOracle(
        RemotePlayer[] players,
        bool[] onPrimary,
        SpatialLoadBenchmark.Fighter[] external,
        NonPlayerCharacter[] npcs)
    {
        foreach (var npc in npcs)
        {
            Assert.That(npc.NewBucket!.Count(x => ReferenceEquals(x, npc)), Is.EqualTo(1));
            for (int i = 0; i < players.Length; i++)
            {
                bool expected = onPrimary[i] && InBucketRange(players[i].Position, npc.Position, 8);
                Assert.That(npc.Observers.Contains(players[i]), Is.EqualTo(expected));
                Assert.That(players[i].ObservingBuckets.Contains(npc.NewBucket!), Is.EqualTo(expected));
            }

            foreach (var fighter in external)
            {
                bool expected = InBucketRange(fighter.Position, npc.Position, 8);
                Assert.That(npc.Observers.Contains(fighter), Is.EqualTo(expected));
                Assert.That(fighter.ObservingBuckets.Contains(npc.NewBucket!), Is.EqualTo(expected));
            }
        }
    }

    private static bool InBucketRange(Point viewerPos, Point targetPos, int range)
    {
        int bx = targetPos.X / 8;
        int by = targetPos.Y / 8;
        int minX = Math.Max(0, viewerPos.X - range) / 8;
        int maxX = Math.Min(255, viewerPos.X + range) / 8;
        int minY = Math.Max(0, viewerPos.Y - range) / 8;
        int maxY = Math.Min(255, viewerPos.Y + range) / 8;
        return bx >= minX && bx <= maxX && by >= minY && by <= maxY;
    }

    private sealed class BenchPlayer : Player
    {
        private static readonly EmptyViews NoViews = new();

        private BenchPlayer(IGameContext context)
            : base(context)
        {
        }

        internal static async Task<BenchPlayer> CreateAsync(IGameContext context, GameMap map, Point position, int id)
        {
            var player = new BenchPlayer(context)
            {
                Account = new Persistence.BasicModel.Account(),
                IsAlive = true,
            };
            var character = new Persistence.BasicModel.Character
            {
                Name = $"B{id:D4}",
                CurrentMap = context.Configuration.Maps.First(),
                CharacterClass = new Persistence.BasicModel.CharacterClass(),
                Inventory = new Persistence.BasicModel.ItemStorage(),
                PositionX = position.X,
                PositionY = position.Y,
            };
            await player.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.LoginScreen).ConfigureAwait(false);
            await player.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.Authenticated).ConfigureAwait(false);
            await player.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.CharacterSelection).ConfigureAwait(false);
            await player.SetSelectedCharacterAsync(character).ConfigureAwait(false);
            if (player.CurrentMap is { } old)
            {
                await old.RemoveAsync(player).ConfigureAwait(false);
            }

            player.SetCurrentMapSilently(map);
            player.Position = position;
            player.IsAlive = true;
            await map.AddAsync(player).ConfigureAwait(false);
            return player;
        }

        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => NoViews;
    }

    private sealed class EmptyViews : ICustomPlugInContainer<IViewPlugIn>
    {
        public T? GetPlugIn<T>()
            where T : class, IViewPlugIn
            => null;
    }
}
