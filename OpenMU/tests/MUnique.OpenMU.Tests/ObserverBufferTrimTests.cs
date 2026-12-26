// <copyright file="ObserverBufferTrimTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Responsibility: Verify bounded capacity trimming for ObserverToWorldViewAdapter and ScopeViewDelta.
// Entrypoints: NUnit regression tests and OPENMU_TRIM_BENCH=1 hotspot-drain A/B benchmark.
// Collaborators: ObserverToWorldViewAdapter, ScopeViewDelta, GameMap, NonPlayerCharacter.
// Invariants: Post-spike drains reclaim oversized backing arrays without reallocating steady-state buffers.
namespace MUnique.OpenMU.Tests;

using System.Collections;
using System.Diagnostics;
using System.Reflection;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>
/// Regression tests and benchmark for OMU-02 observer and <see cref="ScopeViewDelta"/> buffer trimming.
/// </summary>
[TestFixture]
public sealed class ObserverBufferTrimTests
{
    private const int HotspotActorCount = 1000;
    private const int SteadyStateActorCount = 64;
    private const int MaxPostTrimDictionaryEntries = 64;

    private static readonly FieldInfo ObservingObjectsField = typeof(ObserverToWorldViewAdapter)
        .GetField("_observingObjects", BindingFlags.Instance | BindingFlags.NonPublic)!;

    private static readonly FieldInfo DeltaField = typeof(ObserverToWorldViewAdapter)
        .GetField("_delta", BindingFlags.Instance | BindingFlags.NonPublic)!;

    private static readonly string[] DeltaListFieldNames =
    [
        "_subscribe",
        "_unsubscribe",
        "_left",
        "_dropIds",
        "_players",
        "_npcs",
        "_items",
        "_money",
    ];

    /// <summary>
    /// Verifies that draining 1000 actors via departures while the observer stays on the same map
    /// (retaining its self-entry) trims both <c>_observingObjects</c> and <see cref="ScopeViewDelta"/> buffers.
    /// </summary>
    /// <returns>The asynchronous test task.</returns>
    [Test]
    public async Task HotspotDepartureDrainTrimsAdapterAndDeltaBuffersAsync()
    {
        var map = CreateMap();
        var selfObserver = new StubSelfObserver(map);
        var adapter = new ObserverToWorldViewAdapter(selfObserver, 12);
        var actors = CreateNpcs(map, HotspotActorCount);

        await adapter.LocateableAddedAsync(selfObserver).ConfigureAwait(false);
        await adapter.NewLocateablesInScopeAsync(actors).ConfigureAwait(false);

        int peakEntriesLength = GetDictionaryEntriesArray(adapter).Length;
        Assert.That(peakEntriesLength, Is.GreaterThan(HotspotActorCount));
        AssertMaxDeltaCapacityAtMost(adapter, ScopeViewDelta.DefaultRetainedScratchCapacity);

        await adapter.LocateablesOutOfScopeAsync(actors).ConfigureAwait(false);

        Assert.That(GetDictionaryCount(adapter), Is.EqualTo(1));
        Assert.That(GetDictionaryEntriesArray(adapter).Length, Is.LessThanOrEqualTo(MaxPostTrimDictionaryEntries));
        AssertMaxDeltaCapacityAtMost(adapter, ScopeViewDelta.DefaultRetainedScratchCapacity);
    }

    /// <summary>
    /// Verifies that <see cref="ObserverToWorldViewAdapter.ClearObservingObjectsListAsync"/> trims oversized
    /// backing storage after a 1000-actor hotspot spike.
    /// </summary>
    /// <returns>The asynchronous test task.</returns>
    [Test]
    public async Task ClearObservingObjectsListTrimsOversizedBuffersAsync()
    {
        var map = CreateMap();
        var adapter = new ObserverToWorldViewAdapter(CreateWorldObserverMock(), 12);
        var actors = CreateNpcs(map, HotspotActorCount);

        await adapter.NewLocateablesInScopeAsync(actors).ConfigureAwait(false);
        Assert.That(GetDictionaryEntriesArray(adapter).Length, Is.GreaterThan(HotspotActorCount));

        await adapter.ClearObservingObjectsListAsync().ConfigureAwait(false);

        Assert.That(GetDictionaryCount(adapter), Is.EqualTo(0));
        Assert.That(GetDictionaryEntriesArray(adapter).Length, Is.LessThanOrEqualTo(MaxPostTrimDictionaryEntries));
        AssertMaxDeltaCapacityAtMost(adapter, ScopeViewDelta.DefaultRetainedScratchCapacity);
    }

    /// <summary>
    /// Verifies that steady-state scopes at or below the high-water threshold do not reallocate backing arrays
    /// on departure drains or map-change clears.
    /// </summary>
    /// <returns>The asynchronous test task.</returns>
    [Test]
    public async Task SteadyStateScopeDoesNotReallocateBackingBuffersAsync()
    {
        var map = CreateMap();
        var adapter = new ObserverToWorldViewAdapter(CreateWorldObserverMock(), 12);
        var actors = CreateNpcs(map, SteadyStateActorCount);

        await adapter.NewLocateablesInScopeAsync(actors).ConfigureAwait(false);
        var entriesBeforeDrain = GetDictionaryEntriesArray(adapter);

        await adapter.LocateablesOutOfScopeAsync(actors).ConfigureAwait(false);
        var capacitiesAfterFirstCycle = GetDeltaListCapacities(adapter);
        Assert.That(GetDictionaryEntriesArray(adapter), Is.SameAs(entriesBeforeDrain));

        await adapter.NewLocateablesInScopeAsync(actors).ConfigureAwait(false);
        await adapter.LocateablesOutOfScopeAsync(actors).ConfigureAwait(false);
        await adapter.NewLocateablesInScopeAsync(actors).ConfigureAwait(false);
        await adapter.ClearObservingObjectsListAsync().ConfigureAwait(false);

        Assert.That(GetDictionaryEntriesArray(adapter), Is.SameAs(entriesBeforeDrain));
        Assert.That(GetDeltaListCapacities(adapter), Is.EqualTo(capacitiesAfterFirstCycle));
    }

    /// <summary>
    /// Verifies that <see cref="ScopeViewDelta.Reset"/> trims all eight scratch lists when they exceed
    /// <see cref="ScopeViewDelta.MaxRetainedScratchCapacity"/>.
    /// </summary>
    [Test]
    public void ScopeViewDeltaResetTrimsAllEightOversizedScratchLists()
    {
        var delta = new ScopeViewDelta();
        PopulateAllDeltaLists(delta, ScopeViewDelta.MaxRetainedScratchCapacity + 20);

        foreach (var (name, capacity) in GetDeltaListCapacities(delta))
        {
            Assert.That(capacity, Is.GreaterThan(ScopeViewDelta.MaxRetainedScratchCapacity), name);
        }

        delta.Reset();

        foreach (var (name, capacity) in GetDeltaListCapacities(delta))
        {
            Assert.That(capacity, Is.EqualTo(ScopeViewDelta.DefaultRetainedScratchCapacity), name);
        }
    }

    /// <summary>
    /// Verifies that <see cref="ScopeViewDelta.Reset"/> preserves capacities at or below the high-water threshold.
    /// </summary>
    [Test]
    public void ScopeViewDeltaResetPreservesSteadyStateCapacities()
    {
        var delta = new ScopeViewDelta();
        PopulateAllDeltaLists(delta, SteadyStateActorCount);
        var capacitiesBeforeReset = GetDeltaListCapacities(delta);

        delta.Reset();

        Assert.That(GetDeltaListCapacities(delta), Is.EqualTo(capacitiesBeforeReset));
    }

    /// <summary>
    /// Measures hotspot spike-and-drain latency, allocations, and retained Gen2 memory for A/B comparison.
    /// </summary>
    /// <returns>The asynchronous benchmark task.</returns>
    [Test]
    public async Task HotspotDrainBenchmarkAsync()
    {
        if (Environment.GetEnvironmentVariable("OPENMU_TRIM_BENCH") != "1")
        {
            Assert.Ignore("Run in an isolated testhost with OPENMU_TRIM_BENCH=1.");
        }

        const int observerCount = 64;
        const int cycles = 25;
        var map = CreateMap();
        var actors = CreateNpcs(map, HotspotActorCount);
        var adapters = new ObserverToWorldViewAdapter[observerCount];
        var selfObservers = new StubSelfObserver[observerCount];
        for (int i = 0; i < observerCount; i++)
        {
            selfObservers[i] = new StubSelfObserver(map);
            adapters[i] = new ObserverToWorldViewAdapter(selfObservers[i], 12);
            await adapters[i].LocateableAddedAsync(selfObservers[i]).ConfigureAwait(false);
        }

        // Warmup JIT and steady paths before timing.
        await RunHotspotCycleAsync(adapters, actors, clearInsteadOfDepart: false).ConfigureAwait(false);
        await RunHotspotCycleAsync(adapters, actors, clearInsteadOfDepart: true).ConfigureAwait(false);

        var cycleMs = new double[cycles];
        long allocStart = GC.GetTotalAllocatedBytes(true);

        for (int c = 0; c < cycles; c++)
        {
            long startTs = Stopwatch.GetTimestamp();
            await RunHotspotCycleAsync(adapters, actors, clearInsteadOfDepart: (c & 1) == 1).ConfigureAwait(false);
            cycleMs[c] = Stopwatch.GetElapsedTime(startTs).TotalMilliseconds;
        }

        long allocatedBytes = GC.GetTotalAllocatedBytes(true) - allocStart;

        // Measure retained memory at hotspot peak (before drain) and after departure drain.
        for (int i = 0; i < adapters.Length; i++)
        {
            await adapters[i].NewLocateablesInScopeAsync(actors).ConfigureAwait(false);
        }

        var peakMem = CollectRetainedMemory();
        int peakEntries = GetDictionaryEntriesArray(adapters[0]).Length;

        for (int i = 0; i < adapters.Length; i++)
        {
            await adapters[i].LocateablesOutOfScopeAsync(actors).ConfigureAwait(false);
        }

        var postDrainMem = CollectRetainedMemory();
        int drainedEntries = GetDictionaryEntriesArray(adapters[0]).Length;
        int drainedDeltaMaxCap = GetDeltaListCapacities(adapters[0]).Values.Max();

        GC.KeepAlive(adapters);
        GC.KeepAlive(actors);

        Array.Sort(cycleMs);
        double p50 = Percentile(cycleMs, 0.50);
        double p95 = Percentile(cycleMs, 0.95);
        double p99 = Percentile(cycleMs, 0.99);

        TestContext.Progress.WriteLine(
            $"TRIM_BENCH observers={observerCount} actors={HotspotActorCount} cycles={cycles} " +
            $"p50Ms={p50:F3} p95Ms={p95:F3} p99Ms={p99:F3} allocBytes={allocatedBytes} " +
            $"retainedBefore={peakMem} retainedAfter={postDrainMem} " +
            $"entriesBeforeDrain={peakEntries} entriesAfterDrain={drainedEntries} " +
            $"deltaMaxCapAfterDrain={drainedDeltaMaxCap}");
    }

    private static async Task RunHotspotCycleAsync(
        ObserverToWorldViewAdapter[] adapters,
        NonPlayerCharacter[] actors,
        bool clearInsteadOfDepart)
    {
        for (int i = 0; i < adapters.Length; i++)
        {
            await adapters[i].NewLocateablesInScopeAsync(actors).ConfigureAwait(false);
        }

        for (int i = 0; i < adapters.Length; i++)
        {
            if (clearInsteadOfDepart)
            {
                await adapters[i].ClearObservingObjectsListAsync().ConfigureAwait(false);
            }
            else
            {
                await adapters[i].LocateablesOutOfScopeAsync(actors).ConfigureAwait(false);
            }
        }
    }

    private static long CollectRetainedMemory()
    {
        GC.Collect(2, GCCollectionMode.Forced, true);
        GC.WaitForPendingFinalizers();
        GC.Collect(2, GCCollectionMode.Forced, true);
        var gen2 = GC.GetGCMemoryInfo().GenerationInfo[2];
        return gen2.SizeAfterBytes - gen2.FragmentationAfterBytes;
    }

    private static double Percentile(double[] sortedValues, double percentile)
    {
        int index = (int)Math.Ceiling(percentile * sortedValues.Length) - 1;
        return sortedValues[Math.Clamp(index, 0, sortedValues.Length - 1)];
    }

    private static GameMap CreateMap()
        => new(new GameMapDefinition(), TimeSpan.FromSeconds(10), 8);

    private static NonPlayerCharacter[] CreateNpcs(GameMap map, int count)
    {
        var spawnArea = new MonsterSpawnArea();
        var definition = new MonsterDefinition();
        var actors = new NonPlayerCharacter[count];
        for (int i = 0; i < count; i++)
        {
            actors[i] = new NonPlayerCharacter(spawnArea, definition, map)
            {
                Id = (ushort)(i + 1),
                Position = new Point(128, 128),
            };
        }

        return actors;
    }

    private static void PopulateAllDeltaLists(ScopeViewDelta delta, int count)
    {
        var map = CreateMap();
        var gameContext = GameContextTestHelper.CreateGameContext();
        var npcs = CreateNpcs(map, count);
        var player = new Player(gameContext) { IsAlive = true };
        var droppedItem = new DroppedItem(new Basic.Item(), new Point(10, 10), map, null, null);
        var droppedMoney = new DroppedMoney(100, new Point(10, 10), map);

        for (int i = 0; i < count; i++)
        {
            delta.Add(player);
            delta.Add(npcs[i]);
            delta.Add(droppedItem);
            delta.Add(droppedMoney);
            delta.Remove(npcs[i]);
            delta.Remove(droppedItem);
        }
    }

    private static IWorldObserver CreateWorldObserverMock()
    {
        var viewPlugIns = new Mock<ICustomPlugInContainer<IViewPlugIn>>();
        var worldObserver = new Mock<IWorldObserver>();
        worldObserver.Setup(o => o.ViewPlugIns).Returns(viewPlugIns.Object);
        return worldObserver.Object;
    }

    private static Array GetDictionaryEntriesArray(ObserverToWorldViewAdapter adapter)
    {
        var dictionary = ObservingObjectsField.GetValue(adapter)!;
        var entriesField = dictionary.GetType().GetField("_entries", BindingFlags.Instance | BindingFlags.NonPublic)!;
        return (Array)entriesField.GetValue(dictionary)!;
    }

    private static int GetDictionaryCount(ObserverToWorldViewAdapter adapter)
        => ((ICollection)ObservingObjectsField.GetValue(adapter)!).Count;

    private static void AssertMaxDeltaCapacityAtMost(ObserverToWorldViewAdapter adapter, int expectedMaxCapacity)
    {
        foreach (var (name, capacity) in GetDeltaListCapacities(adapter))
        {
            Assert.That(capacity, Is.LessThanOrEqualTo(expectedMaxCapacity), name);
        }
    }

    private static Dictionary<string, int> GetDeltaListCapacities(ObserverToWorldViewAdapter adapter)
        => GetDeltaListCapacities((ScopeViewDelta)DeltaField.GetValue(adapter)!);

    private static Dictionary<string, int> GetDeltaListCapacities(ScopeViewDelta delta)
    {
        var capacities = new Dictionary<string, int>(DeltaListFieldNames.Length);
        foreach (var fieldName in DeltaListFieldNames)
        {
            var field = typeof(ScopeViewDelta).GetField(fieldName, BindingFlags.Instance | BindingFlags.NonPublic)!;
            var list = field.GetValue(delta)!;
            var capacityProp = list.GetType().GetProperty("Capacity", BindingFlags.Instance | BindingFlags.Public)!;
            capacities[fieldName] = (int)capacityProp.GetValue(list)!;
        }

        return capacities;
    }

    private sealed class StubSelfObserver(GameMap map) : IWorldObserver, ILocateable
    {
        private readonly ICustomPlugInContainer<IViewPlugIn> _viewPlugIns =
            new Mock<ICustomPlugInContainer<IViewPlugIn>>().Object;

        public ushort Id => 1;

        public GameMap CurrentMap => map;

        public Point Position { get; set; } = new(128, 128);

        public ICustomPlugInContainer<IViewPlugIn> ViewPlugIns => this._viewPlugIns;

        public ILogger Logger => NullLogger.Instance;

        public int InfoRange => 12;

        public ValueTask LocateableAddedAsync(ILocateable item) => ValueTask.CompletedTask;

        public ValueTask LocateableRemovedAsync(ILocateable item) => ValueTask.CompletedTask;

        public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> oldObjects) => ValueTask.CompletedTask;

        public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> newObjects) => ValueTask.CompletedTask;
    }
}
