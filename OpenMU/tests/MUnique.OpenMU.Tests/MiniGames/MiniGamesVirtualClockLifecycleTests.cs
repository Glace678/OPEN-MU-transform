// <copyright file="MiniGamesVirtualClockLifecycleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.Tests.MiniGames;

using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Pathfinding;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Drives actual context state, reward, view, spawn and persistence effects using one clock.</summary>
[TestFixture]
[NonParallelizable]
public class MiniGamesVirtualClockLifecycleTests
{
    [Test]
    public async Task ChaosCastleFullMatchAsync()
    {
        var r = new VirtualMatchRealm(MiniGameType.ChaosCastle);
        r.ChangeTerrain(0, 0, 10, TerrainAttributeType.Safezone);
        r.ChangeTerrain(1, 61, 11, TerrainAttributeType.NoGround);
        r.ChangeTerrain(2, 10, 12, TerrainAttributeType.NoGround);
        r.ChangeTerrain(3, 10, 13, TerrainAttributeType.NoGround);
        r.Match.Map.Terrain.SafezoneMap[10, 10] = true;
        var winner = await r.EnterAsync("Alice");
        var eliminated = await r.EnterAsync("Bern");
        var status = View<IChaosCastleStateViewPlugin>(winner);
        await r.StartAsync();
        Assert.That(r.Match.Map.Terrain.SafezoneMap[10, 10], Is.False);
        Assert.That(r.Monsters.Count + r.Match.PlayerCount, Is.EqualTo(100));
        var killed = VirtualMatchRealm.Death(winner);
        r.Match.OnWorldDeath(eliminated, killed);
        eliminated.IsAlive = false;
        await r.Match.Map.RemoveAsync(eliminated);
        var origin = winner.Position;
        await r.Monsters[0].ApplyPoisonDamageAsync(winner, 1000);
        Assert.That(r.Monsters[0].LastDeath!.KillerName, Is.EqualTo(winner.Name));
        await r.StepAsync(1);
        Assert.That(winner.Position, Is.Not.EqualTo(origin), "server explosion must move a nearby entrant");
        for (int i = 1; i < 60; i++)
        {
            r.Match.OnWorldDeath(r.Monsters[i], killed);
        }

        await r.StepAsync(1);
        await ShrinkAsync(r, winner, 60, 70);
        await ShrinkAsync(r, winner, 70, 80);
        var stages = status.Invocations.Select(i => (ChaosCastleStatus)i.Arguments[0]).Distinct().ToArray();
        Assert.That(stages, Does.Contain(ChaosCastleStatus.RunningShrinkingStageOne));
        Assert.That(stages, Does.Contain(ChaosCastleStatus.RunningShrinkingStageTwo));
        Assert.That(stages, Does.Contain(ChaosCastleStatus.RunningShrinkingStageThree));
        Assert.That(r.Match.Map.Terrain.WalkMap[13, 13], Is.False);
        foreach (var monster in r.Monsters.Skip(80).SkipLast(1))
        {
            r.Match.OnWorldDeath(monster, killed);
        }

        r.Clock.Advance(TimeSpan.FromSeconds(VirtualMatchRealm.MatchSeconds - 4), false);
        r.Match.OnWorldDeath(r.Monsters[^1], killed);
        r.Match.OnWorldDeath(r.Monsters[^1], killed);
        await r.Match.TickAsync();
        Assert.That(r.Match.State, Is.EqualTo(MiniGameState.Ended));
        await r.Match.ShowScoreAsync(eliminated);
        Assert.That(View<IBloodCastleScoreTableViewPlugin>(eliminated).Invocations, Is.Empty);
        Assert.That(View<IBloodCastleScoreTableViewPlugin>(winner).Invocations, Has.Count.EqualTo(1));
        Assert.That((await r.RankingsAsync()).Single().Score, Is.EqualTo(197));
        Assert.That(winner.Money, Is.EqualTo(100));
        await r.CloseAsync();
    }

    [TestCase(false)]
    [TestCase(true)]
    public async Task BloodCastleTurnInOrTimeoutAsync(bool turnIn)
    {
        var r = new VirtualMatchRealm(MiniGameType.BloodCastle);
        r.ChangeTerrain(1, 1, 22, TerrainAttributeType.NoGround);
        r.ChangeTerrain(2, 1, 23, TerrainAttributeType.NoGround);
        var player = await r.EnterAsync("Alice");
        var states = View<IBloodCastleStateViewPlugin>(player);
        await r.StartAsync();
        var gate = r.Structure(131);
        var statue = r.Structure(132);
        r.Match.OnWorldDeath(gate, VirtualMatchRealm.Death(player));
        await r.StepAsync(1);
        Assert.That(states.Invocations.Any(i => Equals(i.Arguments[0], BloodCastleStatus.GateDestroyed)), Is.True);
        r.Match.OnWorldDeath(statue, VirtualMatchRealm.Death(player));
        await r.StepAsync(1);
        Assert.That(r.Match.Map.Terrain.WalkMap[23, 23], Is.False);
        var def = new Basic.ItemDefinition { Id = Guid.NewGuid(), Group = 13, Number = 19, Width = 1, Height = 1 };
        var item = new Basic.Item { Id = Guid.NewGuid(), Definition = def, Durability = 1 };
        var drop = new DroppedItem(item, player.Position, r.Match.Map, player);
        await r.Match.Map.AddAsync(drop);
        Assert.That(await player.Inventory!.AddItemAsync(item), Is.True);
        await player.OnPickedUpItemAsync(drop);
        await r.StepAsync(1);
        Assert.That(states.Invocations.Any(i => ReferenceEquals(i.Arguments[4], player)), Is.True);
        if (turnIn)
        {
            var castle = (BloodCastleContext)r.Match;
            await Task.WhenAll(castle.TalkToNpcArchangelAsync(player).AsTask(),
                castle.TalkToNpcArchangelAsync(player).AsTask());
            await r.Match.TickAsync();
        }
        else
        {
            await r.StepAsync(VirtualMatchRealm.MatchSeconds - 3);
        }

        var result = View<IBloodCastleScoreTableViewPlugin>(player).Invocations.Single();
        Assert.That(result.Arguments[0], Is.EqualTo(turnIn));
        Assert.That(player.TryGetQuestItem(out _), Is.False);
        Assert.That(await r.RankingsAsync(), Has.Length.EqualTo(1));
        Assert.That(player.Money, Is.EqualTo(100));
        await r.CloseAsync();
    }

    [Test]
    public async Task DevilSquareIndependentReplaysHaveIdenticalRewardsAndBroadcastsAsync()
    {
        var one = await PlayDevilSquareAsync();
        var two = await PlayDevilSquareAsync();
        Assert.That(two, Is.EqualTo(one));
    }

    [Test]
    public async Task QueuedCallbacksAreObservedAndNoCallbacksSurviveDisposalAsync()
    {
        int failures = 0;
        EventHandler<UnobservedTaskExceptionEventArgs> handler = (_, _) => Interlocked.Increment(ref failures);
        TaskScheduler.UnobservedTaskException += handler;
        try
        {
            var r = new VirtualMatchRealm(MiniGameType.DevilSquare);
            var player = await r.EnterAsync("Alice");
            await r.StartAsync();
            await r.StepAsync(VirtualMatchRealm.MatchSeconds);
            var afterEnd = await r.RankingsAsync();
            r.Match.OnWorldDeath(r.Monster(), VirtualMatchRealm.Death(player));
            await r.StepAsync(1);
            Assert.That(await r.RankingsAsync(), Is.EqualTo(afterEnd));
            await r.CloseAsync();
            var notices = View<IMiniGameScoreTableViewPlugin>(player).Invocations.Count;
            await r.StepAsync(604800);
            Assert.That(View<IMiniGameScoreTableViewPlugin>(player).Invocations.Count, Is.EqualTo(notices));
            Assert.That(r.Clock.ActiveTimers, Is.Zero);
            Assert.That(r.Waves, Is.Empty);
            GC.Collect();
            GC.WaitForPendingFinalizers();
            Assert.That(failures, Is.Zero);
        }
        finally
        {
            TaskScheduler.UnobservedTaskException -= handler;
        }
    }

    private static Mock<T> View<T>(Player player)
        where T : class, MUnique.OpenMU.GameLogic.Views.IViewPlugIn =>
        Mock.Get(player.ViewPlugIns.GetPlugIn<T>()!);

    private static async Task ShrinkAsync(VirtualMatchRealm r, Player player, int start, int end)
    {
        foreach (var monster in r.Monsters.Skip(start).Take(end - start))
        {
            r.Match.OnWorldDeath(monster, VirtualMatchRealm.Death(player));
        }

        await r.StepAsync(1);
    }

    private static async Task<string[]> PlayDevilSquareAsync()
    {
        var r = new VirtualMatchRealm(MiniGameType.DevilSquare);
        for (byte number = 1; number <= 3; number++)
        {
            r.Definition.SpawnWaves.Add(new Basic.MiniGameSpawnWave { Id = Guid.NewGuid(), WaveNumber = number,
                StartTime = TimeSpan.FromSeconds((number - 1) * 30), EndTime = TimeSpan.FromSeconds(number * 30) });
        }

        var a = await r.EnterAsync("Alice");
        var b = await r.EnterAsync("Bern");
        await r.StartAsync();
        for (byte i = 1; i <= 3; i++)
        {
            Assert.That(r.Match.IsSpawnWaveActive(i), Is.True);
            await r.WaveMonsters[i].ApplyPoisonDamageAsync(a, 1000);
            await r.StepAsync(30);
            Assert.That(r.Match.IsSpawnWaveActive(i), Is.False);
        }

        await r.StepAsync(VirtualMatchRealm.MatchSeconds - 90);
        Assert.That(r.Waves, Is.EqualTo(new byte[] { 1, 2, 3 }));
        var scores = await r.RankingsAsync();
        Assert.That(scores.Select(e => (e.Name, e.Rank, e.Score)),
            Is.EqualTo(new[] { ("Alice", 1, 3), ("Bern", 2, 0) }));
        var output = scores.Select(e => $"{e.When:O}:{e.Rank}:{e.Name}:{e.Score}").ToList();
        output.AddRange(View<IUpdateMiniGameStateViewPlugIn>(a).Invocations
            .Select(i => $"{i.Arguments[0]}:{i.Arguments[1]}"));
        output.Add($"rewards:{a.Money}:{b.Money}");
        output.Add($"rank-broadcasts:{View<IMiniGameScoreTableViewPlugin>(a).Invocations.Count}");
        Assert.That(a.Money, Is.EqualTo(100));
        Assert.That(b.Money, Is.Zero);
        await r.CloseAsync();
        return output.ToArray();
    }

    /// <summary>Verifies that disposing a match from inside its serialized event queue cannot self-deadlock.</summary>
    [Test]
    public async Task ReEntrantQueueDisposalDoesNotDeadlockAsync()
    {
        var r = new VirtualMatchRealm(MiniGameType.ChaosCastle);
        _ = await r.EnterAsync("Alice");
        await r.StartAsync();
        var logger = Microsoft.Extensions.Logging.Abstractions.NullLogger.Instance;
        var queue = new MatchEventQueue(logger);
        var completed = false;
        await queue.InvokeAsync(() =>
        {
            Assert.That(queue.IsRunningOnQueue, Is.True);
            queue.Complete();
            completed = true;
            return ValueTask.CompletedTask;
        }).AsTask().WaitAsync(TimeSpan.FromSeconds(5));
        await queue.Drained.WaitAsync(TimeSpan.FromSeconds(5));
        Assert.That(completed, Is.True);
        await r.Match.DisposeAsync().AsTask().WaitAsync(TimeSpan.FromSeconds(5));
        Assert.That(r.Match.State, Is.EqualTo(MiniGameState.Disposed));
        Assert.That(r.Clock.ActiveTimers, Is.Zero);
    }
}
