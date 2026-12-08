// Run the identical fixture binary against main/PR assemblies in separate processes.
// Both layouts drive all 60 players, 300 live monsters, 5,000 steps, hit and appearance broadcasts.
namespace MUnique.OpenMU.Tests;

using System.Diagnostics;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.RemoteView;
using Nito.AsyncEx;

/// <summary>Measures end-to-end fanout of a populated synthetic Season Six world.</summary>
[TestFixture]
public sealed class ScopeFanoutBenchmark
{
    /// <summary>Runs one warmed, fixed-size fanout sample in the selected layout.</summary>
    /// <returns>The asynchronous benchmark run.</returns>
    [Test]
    public async Task LiveSeasonSixFanoutAsync()
    {
        if (Environment.GetEnvironmentVariable("OPENMU_FANOUT_BENCH") != "1")
        {
            Assert.Ignore("Run in an otherwise idle testhost with OPENMU_FANOUT_BENCH=1.");
        }

        bool mixed = Environment.GetEnvironmentVariable("OPENMU_FANOUT_LAYOUT") == "mixed";
        var workload = new Workload(mixed);
        await workload.InitializeAsync();
        await workload.RunAsync(120);
        bool instrument = Environment.GetEnvironmentVariable("OPENMU_FANOUT_TRACE") == "1";
        using var trace = instrument ? new ScopeAllocationTrace() : null;
        var before = CollectGen2();
        var gen2Start = GC.CollectionCount(2);
        var retainedStart = before.SizeAfterBytes - before.FragmentationAfterBytes;
        long bytes = GC.GetTotalAllocatedBytes(true);
        long start = Stopwatch.GetTimestamp();
        await workload.RunAsync(5000);
        var elapsed = Stopwatch.GetElapsedTime(start);
        bytes = GC.GetTotalAllocatedBytes(true) - bytes;
        var collections = GC.CollectionCount(2) - gen2Start;
        var after = CollectGen2();
        var retained = after.SizeAfterBytes - after.FragmentationAfterBytes;
        GC.KeepAlive(workload);
        TestContext.Progress.WriteLine($"FANOUT mixed={mixed} steps=5000 players=60 monsters=300 alloc={bytes} " +
            $"elapsedMs={elapsed.TotalMilliseconds:F2} opsPerSec={5000 / elapsed.TotalSeconds:F2} " +
            $"gen2Collections={collections} retainedGen2={retained} retainedDelta={retained - retainedStart} " +
            $"gen2SizeAfter={after.SizeAfterBytes} gen2FragAfter={after.FragmentationAfterBytes}");
        trace?.Report();
    }

    private static GCGenerationInfo CollectGen2()
    {
        // Keep artificial collections outside the throughput/collection interval. Separate live bytes from holes.
        GC.Collect(2, GCCollectionMode.Forced, true);
        GC.WaitForPendingFinalizers();
        GC.Collect(2, GCCollectionMode.Forced, true);
        return GC.GetGCMemoryInfo().GenerationInfo[2];
    }

    private sealed class Workload(bool mixed)
    {
        private readonly ScopeFanoutScene _scene = new();
        private readonly RemotePlayer[] _players = new RemotePlayer[60];
        private readonly Monster[] _monsters = new Monster[300];
        private readonly AsyncLock[] _locks = new AsyncLock[60];
        private readonly AsyncLock[] _monsterLocks = new AsyncLock[300];

        internal async Task InitializeAsync()
        {
            for (int i = 0; i < this._players.Length; i++)
            {
                (this._players[i], _) = await this._scene.PlayerAsync(new(this.PlayerLeft(i), 40));
                this._locks[i] = new();
            }

            for (int i = 0; i < this._monsters.Length; i++)
            {
                this._monsters[i] = await this._scene.MonsterAsync(new(this.MonsterLeft(i), 40));
                this._monsterLocks[i] = new();
            }
        }

        internal Task RunAsync(int total)
            => Task.WhenAll(Enumerable.Range(0, this._players.Length).Select(worker =>
                Task.Run(() => this.WorkerAsync(worker, total))));

        private async Task WorkerAsync(int worker, int total)
        {
            var player = this._players[worker];
            for (int i = worker; i < total; i += this._players.Length)
            {
                var x = FlipEdge(player.Position.X, this.PlayerLeft(worker));
                await this._scene.Map.MoveAsync(player, new(x, 40), this._locks[worker], MoveType.Instant);
                if ((i & 7) == 0)
                {
                    int index = i / 8 % this._monsters.Length;
                    var m = this._monsters[index];
                    byte next = mixed ? FlipEdge(m.Position.X, this.MonsterLeft(index)) : FlipBanks(m.Position.X);
                    await this._scene.Map.MoveAsync(m, new(next, 40), this._monsterLocks[index], MoveType.Instant);
                }

                if ((i & 3) == 0)
                {
                    var target = this._monsters[i / 4 % this._monsters.Length];
                    await target.ForEachWorldObserverAsync<IShowHitPlugIn>(
                        p => p.ShowHitAsync(target, new(15, 2, default)), true);
                }

                if ((i & 15) == 0)
                {
                    var actor = this._players[i / 16 % this._players.Length];
                    actor.OnAppearanceChanged();
                    Player[] only = [actor];
                    await actor.ForEachWorldObserverAsync<INewPlayersInScopePlugIn>(
                        p => p.NewPlayersInScopeAsync(only, false), true);
                }
            }
        }

        private static byte FlipEdge(byte x, byte left) => (byte)(x == left ? left + 1 : left);

        private static byte FlipBanks(byte x) => (byte)(x < 16 ? 24 : 7);

        private byte PlayerLeft(int worker) => mixed ? (byte)(7 + 8 * (worker % 3)) : (byte)15;

        private byte MonsterLeft(int index)
        {
            if (mixed)
            {
                return (byte)(7 + 8 * (index % 5));
            }

            return (byte)((index & 1) == 0 ? 24 : 7);
        }
    }
}
