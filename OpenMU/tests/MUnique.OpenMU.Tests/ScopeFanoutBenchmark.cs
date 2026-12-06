// The identical test binary runs with either main's or the PR's GameLogic/GameServer DLLs.
// Setup and warmup are outside the measured process-wide allocation and elapsed-time interval.
namespace MUnique.OpenMU.Tests;

using System.Diagnostics;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;

[TestFixture]
public sealed class ScopeFanoutBenchmark
{
    [Test]
    public async Task LiveSeasonSixFanoutAsync()
    {
        if (Environment.GetEnvironmentVariable("OPENMU_FANOUT_BENCH") != "1")
        {
            Assert.Ignore("Run in an otherwise idle testhost with OPENMU_FANOUT_BENCH=1.");
        }

        var scene = new ScopeFanoutScene();
        var players = new RemotePlayer[60];
        var monsters = new Monster[300];
        var locks = new AsyncLock[players.Length];
        var monsterLocks = new AsyncLock[monsters.Length];
        for (int i = 0; i < players.Length; i++)
        {
            (players[i], _) = await scene.PlayerAsync(new(15, 40));
            locks[i] = new();
        }

        for (int i = 0; i < monsters.Length; i++)
        {
            byte x = (byte)((i & 1) == 0 ? 24 : 7);
            monsters[i] = await scene.MonsterAsync(new(x, 40));
            monsterLocks[i] = new();
        }

        await Run(120);
        bool instrument = Environment.GetEnvironmentVariable("OPENMU_FANOUT_TRACE") == "1";
        using var trace = instrument ? new ScopeAllocationTrace() : null;
        GC.Collect(2, GCCollectionMode.Forced, true);
        GC.WaitForPendingFinalizers();
        long bytes = GC.GetTotalAllocatedBytes(true);
        long start = Stopwatch.GetTimestamp();
        await Run(5000);
        var elapsed = Stopwatch.GetElapsedTime(start);
        bytes = GC.GetTotalAllocatedBytes(true) - bytes;
        TestContext.Progress.WriteLine($"FANOUT steps=5000 players=60 monsters=300 alloc={bytes} " +
            $"elapsedMs={elapsed.TotalMilliseconds:F2} opsPerSec={5000 / elapsed.TotalSeconds:F2}");

        trace?.Report();

        Task Run(int total) => Task.WhenAll(Enumerable.Range(0, players.Length).Select(worker =>
            Task.Run(async () =>
            {
                var player = players[worker];
                for (int i = worker; i < total; i += players.Length)
                {
                    byte x = (byte)(player.Position.X == 15 ? 16 : 15);
                    await scene.Map.MoveAsync(player, new(x, 40), locks[worker], MoveType.Instant);
                    var index = i % monsters.Length;
                    if ((i & 7) == 0)
                    {
                        var m = monsters[index];
                        byte next = (byte)(m.Position.X < 16 ? 24 : 7);
                        await scene.Map.MoveAsync(m, new(next, 40), monsterLocks[index], MoveType.Instant);
                    }

                    if ((i & 3) == 0)
                    {
                        await monsters[index].ForEachWorldObserverAsync<IShowHitPlugIn>(
                            p => p.ShowHitAsync(monsters[index], new(15, 2, default)), true);
                    }

                    if ((i & 15) == 0)
                    {
                        player.OnAppearanceChanged();
                        Player[] only = [player];
                        await player.ForEachWorldObserverAsync<INewPlayersInScopePlugIn>(
                            p => p.NewPlayersInScopeAsync(only, false), true);
                    }
                }
            })));
    }
}
