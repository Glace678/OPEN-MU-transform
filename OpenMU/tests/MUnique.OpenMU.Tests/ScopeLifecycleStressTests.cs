// Force interleaving of clear, real map re-entry, activity/visibility changes, and competing bucket movement.
namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;

[TestFixture]
public sealed class ScopeLifecycleStressTests
{
    [Test]
    public async Task FiftyThousandConcurrentTransitionsLeaveSymmetricEdgesAsync()
    {
        var scene = new ScopeFanoutScene();
        var second = new GameMap(new GameMapDefinition(), TimeSpan.FromHours(1), 8);
        var (_, witness) = await scene.PlayerAsync(new(15, 40), true);
        witness.Take();
        var players = new RemotePlayer[5];
        var monsters = new Monster[5];
        for (int i = 0; i < players.Length; i++)
        {
            (players[i], _) = await scene.PlayerAsync(new(16, 40));
            monsters[i] = await scene.MonsterAsync(new(24, 40));
        }

        var killer = new SpatialLoadBenchmark.Fighter(scene.Map, new(16, 40), 8);
        var jobs = new List<Task>();
        for (int i = 0; i < players.Length; i++)
        {
            var player = players[i];
            var monster = monsters[i];
            jobs.Add(Task.Run(() => MovePlayerAsync(player, scene.Map, second)));
            jobs.Add(Task.Run(() => MoveMonsterAsync(monster, scene.Map, killer)));
        }

        await Task.WhenAll(jobs).WaitAsync(TimeSpan.FromMinutes(3));
        foreach (var p in players)
        {
            await p.CurrentMap!.RemoveAsync(p);
            await p.ClearObservingObjectsListAsync();
            Assert.That(p.ObservingBuckets, Is.Empty);
        }

        foreach (var monster in monsters)
        {
            await scene.Map.RemoveAsync(monster);
            Assert.That(monster.Observers, Is.Empty);
        }

        ScopeWireHistory.AssertBalanced(witness.Take());
        foreach (var player in players)
        {
            Assert.That(player.Observers.All(observer => ReferenceEquals(observer, player)), Is.True);
        }
    }

    private static async Task MovePlayerAsync(RemotePlayer player, GameMap first, GameMap second)
    {
        var gate = new AsyncLock();
        var visibility = new SimpleElement(0, AggregateType.AddRaw);
        player.Attributes!.AddElement(visibility, Stats.IsInvisible);
        for (int step = 0; step < 5000; step++)
        {
            var map = player.CurrentMap!;
            if (step % 23 == 0)
            {
                await map.RemoveAsync(player);
                await player.ClearObservingObjectsListAsync();
                var next = ReferenceEquals(map, first) ? second : first;
                player.SetCurrentMapSilently(next);
                await next.AddAsync(player);
            }
            else if (step % 11 == 0)
            {
                bool previous = player.IsInvisible;
                visibility.Value = previous ? 0 : 1;
                Assert.That(player.IsInvisible, Is.Not.EqualTo(previous));
                await map.RespawnAsync(player);
            }
            else
            {
                await map.MoveAsync(player, new((byte)((step & 1) == 0 ? 15 : 16), 40), gate, MoveType.Instant);
            }
        }
    }

    private static async Task MoveMonsterAsync(Monster monster, GameMap map, IAttacker killer)
    {
        var gate = new AsyncLock();
        for (int step = 0; step < 5000; step++)
        {
            if (step % 17 == 0)
            {
                await monster.ReflectDamageAsync(killer, 110);
                Assert.That(monster.IsAlive, Is.False);
                monster.CancelRespawn();
                await map.InitRespawnAsync(monster);
                monster.Initialize();
                await map.AddAsync(monster);
            }
            else
            {
                var x = (byte)((step & 1) == 0 ? 24 : 7);
                await map.MoveAsync(monster, new Point(x, 40), gate, MoveType.Instant);
            }
        }
    }

    [Test]
    public async Task DelayedOldMapRemovalCannotDetachNewBucketsOrPublishOldIdsAsync()
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(15, 40), true);
        var oldNpc = await scene.MonsterAsync(new(15, 40));
        Assert.That(oldNpc.Observers.Contains(viewer), Is.True);
        var next = new GameMap(new GameMapDefinition(), TimeSpan.FromHours(1), 8);
        viewer.SetCurrentMapSilently(next);
        await next.AddAsync(viewer);
        var fresh = new NonPlayerCharacter(new(), new(), next) { Position = new(15, 40) };
        await next.AddAsync(fresh);
        Assert.That(oldNpc.Observers.Contains(viewer), Is.False, "The new binding already cleaned old reverse edges.");
        var buckets = viewer.ObservingBuckets.ToArray();
        sink.Take();
        var oldDropIn = await scene.MonsterAsync(new(15, 40));
        await scene.Map.RemoveAsync(viewer);
        Assert.That(sink.Take(), Is.Empty, "Old map sent a stale enter/leave after the new binding.");
        Assert.That(oldDropIn.Observers.Contains(viewer), Is.False);
        Assert.That(fresh.Observers.Contains(viewer), Is.True);
        Assert.That(viewer.ObservingBuckets.ToArray(), Is.EquivalentTo(buckets));
        Assert.That(viewer.NewBucket, Is.Not.Null);
        await next.RemoveAsync(viewer);
        Assert.That(fresh.Observers, Is.Empty);
    }

    [Test]
    public async Task ReturnToSameMapDoesNotReviveAQueuedDepartureAsync()
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(16, 40), true);
        var npc = await scene.MonsterAsync(new(24, 40));
        sink.Take();
        var output = await sink.OutputLock.LockAsync();
        var moving = scene.Map.MoveAsync(viewer, new(15, 40), new AsyncLock(), MoveType.Instant).AsTask();
        var second = new GameMap(new GameMapDefinition(), TimeSpan.FromHours(1), 8);
        viewer.SetCurrentMapSilently(second);
        var enterSecond = second.AddAsync(viewer).AsTask();
        var leaveFirst = scene.Map.RemoveAsync(viewer).AsTask();
        viewer.SetCurrentMapSilently(scene.Map);
        var returnToFirst = scene.Map.AddAsync(viewer).AsTask();
        try
        {
            Assert.That(moving.IsCompleted, Is.False);
        }
        finally
        {
            output.Dispose();
        }

        await Task.WhenAll(moving, enterSecond, leaveFirst, returnToFirst).WaitAsync(TimeSpan.FromSeconds(10));
        var wire = ScopeWireContractTests.Split(sink.Take());
        Assert.That(wire.Any(f => f[0] == 0xC1 && f[2] == MapObjectOutOfScopeRef.Code), Is.False);
        Assert.That(npc.Observers.Contains(viewer), Is.False);
        await second.RemoveAsync(viewer);
        await scene.Map.RemoveAsync(viewer);
    }

    [TestCase(false)]
    [TestCase(true)]
    public async Task StaleOldMapCannotPublishAcrossCompletedClearAsync(bool departing)
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new((byte)(departing ? 16 : 15), 40), true);
        var npc = await scene.MonsterAsync(new(24, 40));
        sink.Take();
        var output = await sink.OutputLock.LockAsync();
        var target = new Point((byte)(departing ? 15 : 16), 40);
        var move = scene.Map.MoveAsync(viewer, target, new AsyncLock(), MoveType.Instant).AsTask();
        var clear = viewer.ClearObservingObjectsListAsync().AsTask();
        Assert.That(clear.IsCompleted, Is.False);
        output.Dispose();
        await Task.WhenAll(move, clear).WaitAsync(TimeSpan.FromSeconds(10));
        var raced = ScopeWireContractTests.Split(sink.Take());
        Assert.That(raced.Any(f => f[0] == 0xC2 && f[3] == AddNpcsToScopeRef.Code), Is.False,
            "The queued old NPC frame must be rejected after acquiring the writer lock.");
        Assert.That(raced.Any(f => f[0] == 0xC1 && f[2] == MapObjectOutOfScopeRef.Code), Is.False,
            "The old-map departure must not enter a remapped connection.");
        await viewer.LocateableRemovedAsync(npc);
        Assert.That(sink.Take(), Is.Empty, "Duplicate old-map leave after the generation barrier.");
        Assert.That(npc.Observers.Contains(viewer), Is.False);
        Assert.That(viewer.Observers.Contains(viewer), Is.True);
    }
}
