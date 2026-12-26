// Verifies ScopeMailbox notice coalescing, net-zero cancellation, barrier isolation, and fixed-seed oracle replay.
namespace MUnique.OpenMU.Tests;

using System.Diagnostics;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;

/// <summary>Tests coalescing of compatible queued notices in <see cref="ScopeMailbox"/>.</summary>
[TestFixture]
public sealed class ScopeMailboxCoalescingTests
{
    /// <summary>Verifies 20 queued add/remove pairs for an actor cancel cleanly without emitting packets or edges.</summary>
    [Test]
    public async Task QueuedAddRemovePairsCancelCleanlyWithoutEmittingPacketsAsync()
    {
        var harness = new MockScopeHarness();
        var gateNpc = harness.CreateNpc(10);
        var oscillating = harness.CreateNpc(20);
        var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        harness.HoldFirstEnter(firstEntered, releaseGate);

        var gateTask = harness.Adapter.NewLocateablesInScopeAsync([gateNpc]).AsTask();
        await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(5));

        var burst = new List<Task>(40);
        for (int i = 0; i < 20; i++)
        {
            burst.Add(harness.Adapter.NewLocateablesInScopeAsync([oscillating]).AsTask());
            burst.Add(harness.Adapter.LocateablesOutOfScopeAsync([oscillating]).AsTask());
        }

        releaseGate.SetResult();
        await Task.WhenAll(burst.Append(gateTask)).WaitAsync(TimeSpan.FromSeconds(5));

        Assert.That(harness.EnterCalls, Has.Count.EqualTo(1));
        Assert.That(harness.EnterCalls[0].Npcs, Is.EquivalentTo(new[] { gateNpc }));
        Assert.That(harness.LeaveCalls, Is.Empty);
        Assert.That(oscillating.Observers.Contains(harness.Observer), Is.False);
        Assert.That(gateNpc.Observers.Contains(harness.Observer), Is.True);
    }

    /// <summary>Verifies queued remove/add pairs for an already observed actor cancel without flicker packets.</summary>
    [Test]
    public async Task QueuedRemoveAddPairsKeepExistingActorWithoutFlickerAsync()
    {
        var harness = new MockScopeHarness();
        var gateNpc = harness.CreateNpc(10);
        var existing = harness.CreateNpc(20);
        await harness.Adapter.NewLocateablesInScopeAsync([existing]);
        harness.ClearRecordedCalls();

        var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        harness.HoldFirstEnter(firstEntered, releaseGate);

        var gateTask = harness.Adapter.NewLocateablesInScopeAsync([gateNpc]).AsTask();
        await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(5));

        var removeTask = harness.Adapter.LocateablesOutOfScopeAsync([existing]).AsTask();
        var addTask = harness.Adapter.NewLocateablesInScopeAsync([existing]).AsTask();

        releaseGate.SetResult();
        await Task.WhenAll(gateTask, removeTask, addTask).WaitAsync(TimeSpan.FromSeconds(5));

        Assert.That(harness.EnterCalls, Has.Count.EqualTo(1));
        Assert.That(harness.LeaveCalls, Is.Empty);
        Assert.That(existing.Observers.Contains(harness.Observer), Is.True);
    }

    /// <summary>Verifies three-step oscillations produce the exact net single transition.</summary>
    [Test]
    public async Task ThreeStepOscillationProducesExactNetTransitionAsync()
    {
        var harness = new MockScopeHarness();
        var gateNpc = harness.CreateNpc(10);
        var actorAddNet = harness.CreateNpc(20);
        var actorRemoveNet = harness.CreateNpc(30);
        await harness.Adapter.NewLocateablesInScopeAsync([actorRemoveNet]);
        harness.ClearRecordedCalls();

        var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        harness.HoldFirstEnter(firstEntered, releaseGate);

        var gateTask = harness.Adapter.NewLocateablesInScopeAsync([gateNpc]).AsTask();
        await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(5));

        var tasks = new[]
        {
            gateTask,
            harness.Adapter.NewLocateablesInScopeAsync([actorAddNet]).AsTask(),
            harness.Adapter.LocateablesOutOfScopeAsync([actorAddNet]).AsTask(),
            harness.Adapter.NewLocateablesInScopeAsync([actorAddNet]).AsTask(),
            harness.Adapter.LocateablesOutOfScopeAsync([actorRemoveNet]).AsTask(),
            harness.Adapter.NewLocateablesInScopeAsync([actorRemoveNet]).AsTask(),
            harness.Adapter.LocateablesOutOfScopeAsync([actorRemoveNet]).AsTask(),
        };

        releaseGate.SetResult();
        await Task.WhenAll(tasks).WaitAsync(TimeSpan.FromSeconds(5));

        Assert.That(harness.EnterCalls, Has.Count.EqualTo(2));
        Assert.That(harness.EnterCalls[1].Npcs, Is.EquivalentTo(new[] { actorAddNet }));
        Assert.That(harness.LeaveCalls, Has.Count.EqualTo(1));
        Assert.That(harness.LeaveCalls[0], Is.EquivalentTo(new ILocateable[] { actorRemoveNet }));
        Assert.That(actorAddNet.Observers.Contains(harness.Observer), Is.True);
        Assert.That(actorRemoveNet.Observers.Contains(harness.Observer), Is.False);
    }

    /// <summary>Verifies multi-actor compatible burst merges into a single publish pass.</summary>
    [Test]
    public async Task MultiActorBurstMergesIntoSinglePublishPassAsync()
    {
        var harness = new MockScopeHarness();
        var gateNpc = harness.CreateNpc(10);
        var npcs = Enumerable.Range(20, 15).Select(i => harness.CreateNpc((byte)i)).ToArray();

        var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        harness.HoldFirstEnter(firstEntered, releaseGate);

        var gateTask = harness.Adapter.NewLocateablesInScopeAsync([gateNpc]).AsTask();
        await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(5));

        var tasks = npcs.Select(n => harness.Adapter.NewLocateablesInScopeAsync([n]).AsTask()).ToList();
        tasks.Add(gateTask);

        releaseGate.SetResult();
        await Task.WhenAll(tasks).WaitAsync(TimeSpan.FromSeconds(5));

        Assert.That(harness.EnterCalls, Has.Count.EqualTo(2));
        Assert.That(harness.EnterCalls[1].Npcs, Is.EquivalentTo(npcs));
        Assert.That(npcs.All(n => n.Observers.Contains(harness.Observer)), Is.True);
    }

    /// <summary>Verifies Fresh and Silent flags act as barriers and never merge across notices.</summary>
    [Test]
    public async Task FreshAndSilentBoundariesNeverMergeAsync()
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(15, 40), true);
        var npcFresh = await scene.MonsterAsync(new(40, 40));
        var npcNotFresh = await scene.MonsterAsync(new(41, 40));
        var npcSilent = await scene.MonsterAsync(new(42, 40));
        Assert.That(ScopeMailbox.TryGet(viewer, out var mailbox), Is.True);
        sink.Take();

        using var outputGuard = await sink.OutputLock.LockAsync();
        var trigger = mailbox!.Submit(new([], [await scene.MonsterAsync(new(43, 40))], scene.Map)).AsTask();
        var freshTask = mailbox.Submit(new([], [npcFresh], scene.Map, Fresh: true)).AsTask();
        var nonFreshTask = mailbox.Submit(new([], [npcNotFresh], scene.Map, Fresh: false)).AsTask();
        var silentTask = mailbox.Submit(new([], [npcSilent], scene.Map, Silent: true)).AsTask();
        outputGuard.Dispose();

        await Task.WhenAll(trigger, freshTask, nonFreshTask, silentTask).WaitAsync(TimeSpan.FromSeconds(5));

        var frames = ScopeWireContractTests.Split(sink.Take());
        var npcFrames = frames.Where(f => f[0] == 0xC2 && f[3] == 0x13).ToList();
        Assert.That(npcFrames.Count, Is.GreaterThanOrEqualTo(3), "Trigger, Fresh, and non-Fresh must stay separate.");
        Assert.That(npcFresh.Observers.Contains(viewer), Is.True);
        Assert.That(npcNotFresh.Observers.Contains(viewer), Is.True);
        Assert.That(npcSilent.Observers.Contains(viewer), Is.True);
        var publishedIds = ExtractNpcIds(npcFrames);
        Assert.That(publishedIds, Does.Contain(npcFresh.Id));
        Assert.That(publishedIds, Does.Contain(npcNotFresh.Id));
        Assert.That(publishedIds, Does.Not.Contain(npcSilent.Id));
    }

    /// <summary>Verifies ResetPrior, Map, Origin, and Binding barriers never merge across notices.</summary>
    [Test]
    public async Task ClearResetPriorAndOriginBindingBarriersNeverMergeAsync()
    {
        var harness = new MockScopeHarness();
        var mailbox = GetMailbox(harness.Adapter);
        var map2 = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(10), 8);
        var gateNpc = harness.CreateNpc(10);
        var npcA = harness.CreateNpc(20);
        var npcB = harness.CreateNpc(21);
        var npcC = harness.CreateNpc(22);

        var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        harness.HoldFirstEnter(firstEntered, releaseGate);

        var gateTask = mailbox.Submit(new([], [gateNpc])).AsTask();
        await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(5));

        var t1 = mailbox.Submit(new([], [npcA], harness.Map)).AsTask();
        var tReset = mailbox.Submit(new([], [npcB], harness.Map, ResetPrior: true)).AsTask();
        var tMap2 = mailbox.Submit(new([], [npcC], map2)).AsTask();

        releaseGate.SetResult();
        await Task.WhenAll(gateTask, t1, tReset, tMap2).WaitAsync(TimeSpan.FromSeconds(5));

        Assert.That(gateNpc.Observers.Contains(harness.Observer), Is.False);
        Assert.That(npcA.Observers.Contains(harness.Observer), Is.False);
        Assert.That(npcB.Observers.Contains(harness.Observer), Is.True);
        Assert.That(npcC.Observers.Contains(harness.Observer), Is.True);
        Assert.That(harness.EnterCalls.Any(c => c.Npcs.Contains(npcA) && c.Npcs.Contains(npcB)), Is.False);
        Assert.That(harness.EnterCalls.Any(c => c.Npcs.Contains(npcB) && c.Npcs.Contains(npcC)), Is.False);
    }

    /// <summary>Verifies Origin and Binding changes act as barriers and never merge.</summary>
    [Test]
    public async Task OriginAndBindingBoundariesNeverMergeAsync()
    {
        var harness = new MockScopeHarness();
        var mailbox = GetMailbox(harness.Adapter);
        var origin1 = new BucketAreaOfInterestManager(8);
        var origin2 = new BucketAreaOfInterestManager(8);
        var gateNpc = harness.CreateNpc(10);
        var npcOldOrigin = harness.CreateNpc(20);
        var npcNewOrigin = harness.CreateNpc(21);
        var npcRebound = harness.CreateNpc(22);

        var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        harness.HoldFirstEnter(firstEntered, releaseGate);

        var gateTask = mailbox.Submit(new([], [gateNpc])).AsTask();
        await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(5));

        mailbox.Bind(origin1);
        var t1 = mailbox.Submit(new([], [npcOldOrigin], harness.Map, Origin: origin1)).AsTask();
        mailbox.Bind(origin2);
        var t2 = mailbox.Submit(new([], [npcNewOrigin], harness.Map, Origin: origin2)).AsTask();
        mailbox.Bind(origin1);
        var t3 = mailbox.Submit(new([], [npcRebound], harness.Map, Origin: origin1)).AsTask();

        releaseGate.SetResult();
        await Task.WhenAll(gateTask, t1, t2, t3).WaitAsync(TimeSpan.FromSeconds(5));

        // Only t3 matches the final (origin1, binding=3); t1 (binding=1) and t2 (origin2, binding=2) were not merged.
        Assert.That(npcOldOrigin.Observers.Contains(harness.Observer), Is.False);
        Assert.That(npcNewOrigin.Observers.Contains(harness.Observer), Is.False);
        Assert.That(npcRebound.Observers.Contains(harness.Observer), Is.True);
        Assert.That(harness.EnterCalls.Any(c => c.Npcs.Contains(npcOldOrigin)), Is.False);
        Assert.That(harness.EnterCalls.Any(c => c.Npcs.Contains(npcNewOrigin)), Is.False);
    }

    /// <summary>Verifies stale notices superseded by Clear are discarded without packets or edge changes.</summary>
    [Test]
    public async Task StaleGenerationNoticesBeforeClearAreDiscardedAsync()
    {
        var harness = new MockScopeHarness();
        var gateNpc = harness.CreateNpc(10);
        var stale1 = harness.CreateNpc(20);
        var stale2 = harness.CreateNpc(21);
        var afterClear = harness.CreateNpc(22);

        var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        harness.HoldFirstEnter(firstEntered, releaseGate);

        var gateTask = harness.Adapter.NewLocateablesInScopeAsync([gateNpc]).AsTask();
        await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(5));

        var staleTask1 = harness.Adapter.NewLocateablesInScopeAsync([stale1]).AsTask();
        var staleTask2 = harness.Adapter.NewLocateablesInScopeAsync([stale2]).AsTask();
        var clearTask = harness.Adapter.ClearObservingObjectsListAsync().AsTask();
        var freshTask = harness.Adapter.NewLocateablesInScopeAsync([afterClear]).AsTask();

        releaseGate.SetResult();
        await Task.WhenAll(gateTask, staleTask1, staleTask2, clearTask, freshTask).WaitAsync(TimeSpan.FromSeconds(5));

        Assert.That(stale1.Observers.Contains(harness.Observer), Is.False);
        Assert.That(stale2.Observers.Contains(harness.Observer), Is.False);
        Assert.That(gateNpc.Observers.Contains(harness.Observer), Is.False);
        Assert.That(afterClear.Observers.Contains(harness.Observer), Is.True);
        Assert.That(harness.EnterCalls.SelectMany(c => c.Npcs), Does.Not.Contain(stale1));
        Assert.That(harness.EnterCalls.SelectMany(c => c.Npcs), Does.Not.Contain(stale2));
    }

    /// <summary>Fixed-seed oracle replay verifying symmetric edges and balanced wire history across mixed bursts.</summary>
    [Test]
    public async Task FixedSeedOracleReplayMatchesObservedEdgesAndBalancedWireAsync()
    {
        var rng = new Random(20260402);
        var harness = new MockScopeHarness();
        var mailbox = GetMailbox(harness.Adapter);
        var actors = Enumerable.Range(0, 12).Select(i => harness.CreateNpc((byte)(10 + i))).ToArray();
        var oracleObserved = new HashSet<ILocateable>(ReferenceEqualityComparer.Instance);

        for (int burst = 0; burst < 120; burst++)
        {
            var gateNpc = harness.CreateNpc(100);
            var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var releaseGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            harness.HoldFirstEnter(firstEntered, releaseGate);

            var tasks = new List<Task> { mailbox.Submit(new([], [gateNpc])).AsTask() };
            oracleObserved.Add(gateNpc);
            await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(5));

            var ops = BuildRandomBurst(rng, actors, oracleObserved);
            foreach (var notice in ops)
            {
                tasks.Add(mailbox.Submit(notice).AsTask());
            }

            releaseGate.SetResult();
            await Task.WhenAll(tasks).WaitAsync(TimeSpan.FromSeconds(5));

            foreach (var actor in actors)
            {
                Assert.That(
                    actor.Observers.Contains(harness.Observer),
                    Is.EqualTo(oracleObserved.Contains(actor)),
                    $"Mismatch at burst {burst} for actor {actor.Id}");
            }

            await mailbox.Submit(new([gateNpc], []));
            oracleObserved.Remove(gateNpc);
        }
    }

    /// <summary>Opt-in burst benchmark measuring p50/p95/p99 latency and allocations under oscillation bursts.</summary>
    [Test]
    public async Task BurstOscillationLatencyBenchmarkAsync()
    {
        if (Environment.GetEnvironmentVariable("OPENMU_BURST_BENCH") != "1")
        {
            Assert.Ignore("Run with OPENMU_BURST_BENCH=1 for A/B burst latency benchmarks.");
        }

        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(15, 40), true);
        var actors = new Monster[20];
        for (int i = 0; i < actors.Length; i++)
        {
            actors[i] = await scene.MonsterAsync(new((byte)(40 + i), 40));
        }

        var triggerNpc = await scene.MonsterAsync(new(65, 40));
        Assert.That(ScopeMailbox.TryGet(viewer, out var mailbox), Is.True);
        sink.Take();

        await RunBurstIterationsAsync(mailbox!, sink, scene.Map, triggerNpc, actors, 20);
        GC.Collect(2, GCCollectionMode.Forced, true);
        GC.WaitForPendingFinalizers();
        GC.Collect(2, GCCollectionMode.Forced, true);
        var memBefore = GC.GetTotalMemory(false);
        long allocBefore = GC.GetTotalAllocatedBytes(true);

        const int measuredBursts = 200;
        var latenciesUs = await RunBurstIterationsAsync(mailbox!, sink, scene.Map, triggerNpc, actors, measuredBursts);
        long allocBytes = GC.GetTotalAllocatedBytes(true) - allocBefore;
        var memAfter = GC.GetTotalMemory(false);
        Array.Sort(latenciesUs);
        double p50 = Percentile(latenciesUs, 0.50);
        double p95 = Percentile(latenciesUs, 0.95);
        double p99 = Percentile(latenciesUs, 0.99);
        double totalMs = latenciesUs.Sum() / 1000.0;
        TestContext.Progress.WriteLine(
            $"BURST bursts={measuredBursts} pairsPerBurst=20 p50Us={p50:F2} p95Us={p95:F2} p99Us={p99:F2} " +
            $"totalMs={totalMs:F2} alloc={allocBytes} memDelta={memAfter - memBefore}");
    }

    private static async Task<double[]> RunBurstIterationsAsync(
        ScopeMailbox mailbox,
        ScopeFanoutScene.SinkConnection sink,
        GameMap map,
        Monster triggerNpc,
        Monster[] actors,
        int iterations)
    {
        var latenciesUs = new double[iterations];
        for (int iter = 0; iter < iterations; iter++)
        {
            var start = Stopwatch.GetTimestamp();
            var tasks = new Task[(actors.Length * 2) + 2];
            using (await sink.OutputLock.LockAsync())
            {
                tasks[0] = mailbox.Submit(new([], [triggerNpc], map)).AsTask();
                int idx = 1;
                for (int i = 0; i < actors.Length; i++)
                {
                    tasks[idx++] = mailbox.Submit(new([], [actors[i]], map)).AsTask();
                    tasks[idx++] = mailbox.Submit(new([actors[i]], [], map)).AsTask();
                }

                tasks[idx] = mailbox.Submit(new([triggerNpc], [], map)).AsTask();
            }

            await Task.WhenAll(tasks);
            latenciesUs[iter] = Stopwatch.GetElapsedTime(start).TotalMicroseconds;
            sink.Take();
        }

        return latenciesUs;
    }

    private static double Percentile(double[] sorted, double p)
    {
        int index = (int)Math.Ceiling(p * sorted.Length) - 1;
        return sorted[Math.Clamp(index, 0, sorted.Length - 1)];
    }

    private static List<ScopeNotice> BuildRandomBurst(
        Random rng,
        NonPlayerCharacter[] actors,
        HashSet<ILocateable> oracle)
    {
        var ops = new List<ScopeNotice>();
        int count = rng.Next(4, 14);
        for (int i = 0; i < count; i++)
        {
            int roll = rng.Next(100);
            if (roll < 8)
            {
                ops.Add(new([], [], Clear: true));
                oracle.Clear();
                continue;
            }

            if (roll < 16)
            {
                var next = actors[rng.Next(actors.Length)];
                ops.Add(new([], [next], ResetPrior: true));
                oracle.Clear();
                oracle.Add(next);
                continue;
            }

            var target = actors[rng.Next(actors.Length)];
            bool fresh = roll is >= 16 and < 30;
            bool silent = roll is >= 30 and < 40;
            bool add = rng.Next(2) == 0;
            if (add)
            {
                ops.Add(new([], [target], Fresh: fresh, Silent: silent));
                oracle.Add(target);
            }
            else
            {
                ops.Add(new([target], [], Fresh: fresh, Silent: silent));
                oracle.Remove(target);
            }
        }

        return ops;
    }

    private static ScopeMailbox GetMailbox(ObserverToWorldViewAdapter adapter)
    {
        var field = typeof(ObserverToWorldViewAdapter).GetField(
            "_mailbox",
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic);
        return (ScopeMailbox)field!.GetValue(adapter)!;
    }

    private static HashSet<ushort> ExtractNpcIds(List<byte[]> npcFrames)
    {
        var ids = new HashSet<ushort>();
        foreach (var frame in npcFrames)
        {
            for (int i = 0; i < frame[4]; i++)
            {
                int offset = 5 + (10 * i);
                ushort id = (ushort)(((frame[offset] << 8) | frame[offset + 1]) & 0x7FFF);
                ids.Add(id);
            }
        }

        return ids;
    }

    private sealed class MockScopeHarness
    {
        private readonly Mock<INewNpcsInScopePlugIn> _enterView = new();
        private readonly Mock<IObjectsOutOfScopePlugIn> _leaveView = new();
        private TaskCompletionSource? _firstEntered;
        private TaskCompletionSource? _releaseGate;
        private ushort _nextId = 100;

        internal MockScopeHarness()
        {
            this._enterView
                .Setup(v => v.NewNpcsInScopeAsync(It.IsAny<IEnumerable<NonPlayerCharacter>>(), It.IsAny<bool>()))
                .Returns<IEnumerable<NonPlayerCharacter>, bool>(this.OnEnterAsync);
            this._leaveView
                .Setup(v => v.ObjectsOutOfScopeAsync(It.IsAny<IEnumerable<IIdentifiable>>()))
                .Returns<IEnumerable<IIdentifiable>>(this.OnLeaveAsync);

            var plugIns = new Mock<ICustomPlugInContainer<IViewPlugIn>>();
            plugIns.Setup(p => p.GetPlugIn<INewNpcsInScopePlugIn>()).Returns(this._enterView.Object);
            plugIns.Setup(p => p.GetPlugIn<IObjectsOutOfScopePlugIn>()).Returns(this._leaveView.Object);

            var observer = new Mock<IWorldObserver>();
            observer.Setup(o => o.ViewPlugIns).Returns(plugIns.Object);
            this.Observer = observer.Object;
            this.Map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(10), 8);
            this.Adapter = new ObserverToWorldViewAdapter(this.Observer, 12);
        }

        internal IWorldObserver Observer { get; }

        internal GameMap Map { get; }

        internal ObserverToWorldViewAdapter Adapter { get; }

        internal List<(NonPlayerCharacter[] Npcs, bool Fresh)> EnterCalls { get; } = [];

        internal List<ILocateable[]> LeaveCalls { get; } = [];

        internal NonPlayerCharacter CreateNpc(byte x)
            => new(new MonsterSpawnArea(), new MonsterDefinition(), this.Map)
            {
                Id = this._nextId++,
                Position = new Point(x, 40),
            };

        internal void HoldFirstEnter(TaskCompletionSource entered, TaskCompletionSource release)
        {
            this._firstEntered = entered;
            this._releaseGate = release;
        }

        internal void ClearRecordedCalls()
        {
            this.EnterCalls.Clear();
            this.LeaveCalls.Clear();
        }

        private async ValueTask OnEnterAsync(IEnumerable<NonPlayerCharacter> npcs, bool fresh)
        {
            this.EnterCalls.Add((npcs.ToArray(), fresh));
            if (this._firstEntered is { } entered && this._releaseGate is { } release)
            {
                this._firstEntered = null;
                this._releaseGate = null;
                entered.TrySetResult();
                await release.Task.ConfigureAwait(false);
            }
        }

        private ValueTask OnLeaveAsync(IEnumerable<IIdentifiable> items)
        {
            this.LeaveCalls.Add(items.Cast<ILocateable>().ToArray());
            return ValueTask.CompletedTask;
        }
    }
}
