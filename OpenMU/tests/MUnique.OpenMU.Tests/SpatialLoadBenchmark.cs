// <copyright file="SpatialLoadBenchmark.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Diagnostics;
using System.Diagnostics.Tracing;
using System.Threading;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;
using MonsterDefinition = MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition;

/// <summary>Same workload source can be compiled against main. Run outside CI, in a fresh testhost.</summary>
[TestFixture]
public sealed class SpatialLoadBenchmark
{
    private const int MaxSampleCount = 1_000_000;

    private static readonly Prefix? FindPrefix =
        typeof(PathFinder).GetMethod("FindPathPrefix")?.CreateDelegate<Prefix>();

    private static long[]? _samples;
    private static long[]? _lateness;
    private static int _recording;
    private static int _ticks;
    private static int _paths;
    private static int _hits;

    private delegate int Prefix(
        PathFinder finder,
        Point start,
        Point end,
        byte[,] grid,
        bool safe,
        Span<PathResultNode> prefix,
        CancellationToken token);

    /// <summary>Real GameMap, Monster, AI/search, timers and AOI; the network/combat sink is synthetic.</summary>
    [Test]
    public async Task DenseMapAsync()
    {
        if (Environment.GetEnvironmentVariable("OPENMU_SPATIAL_BENCH") != "1")
        {
            Assert.Ignore("Opt-in process-wide performance measurement.");
        }

        var samples = new long[MaxSampleCount];
        var lateness = new long[MaxSampleCount];
        _samples = samples;
        _lateness = lateness;
        try
        {
            using var allocationSamples = Environment.GetEnvironmentVariable("OPENMU_SPATIAL_GC_TRACE") == "1"
                ? new AllocationSamples()
                : null;
            var game = GameContextTestHelper.CreateGameContext();
            var map = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), 8);
            var grid = map.Terrain.AIgrid;
            var finder = new PathFinder(new ScopedGridNetwork());
            grid[104, 99] = grid[104, 100] = grid[104, 101] = 0;

            int Micro(int operations)
            {
                int sum = 0;
                for (int i = 0; i < operations; i++)
                {
                    var a = new Point(100, (byte)(96 + (i % 8)));
                    var b = new Point(111, (byte)(98 + (i % 8)));
                    sum += PathLength(finder, a, b, grid);
                }

                return sum;
            }

            Micro(8192);
            long allocated = GC.GetAllocatedBytesForCurrentThread();
            long stamp = Stopwatch.GetTimestamp();
            int checksum = Micro(100000);
            var elapsed = Stopwatch.GetElapsedTime(stamp);
            long pathBytes = GC.GetAllocatedBytesForCurrentThread() - allocated;
            TestContext.Progress.WriteLine(
                $"PATH operations=100000 successfulChecksum={checksum} "
                + $"opsPerSec={100000 / elapsed.TotalSeconds:F0} allocatedBytes={pathBytes}");

            await RunDenseCrowdWorkloadAsync(game, map, grid, samples, lateness, allocationSamples)
                .ConfigureAwait(false);
        }
        finally
        {
            Volatile.Write(ref _recording, 0);
            _samples = null;
            _lateness = null;
        }
    }

    private static async Task RunDenseCrowdWorkloadAsync(
        IGameContext game,
        GameMap map,
        byte[,] grid,
        long[] samples,
        long[] lateness,
        AllocationSamples? allocationSamples)
    {
        var fighters = new Fighter[200];
        var monsters = new Monster[3000];
        var definition = new MonsterDefinition
        {
            AttackDelay = TimeSpan.FromMilliseconds(250),
            ViewRange = 30,
            ObjectKind = NpcObjectKind.Monster,
        };
        long initialTimers = Timer.ActiveCount;
        for (int i = 0; i < fighters.Length; i++)
        {
            fighters[i] = new Fighter(map, new Point((byte)(96 + (i % 16)), (byte)(96 + ((i / 16) % 16))), 8);
            await map.AddAsync(fighters[i]).ConfigureAwait(false);
        }

        for (int i = 0; i < monsters.Length; i++)
        {
            byte x = (byte)(96 + (i % 16));
            byte y = (byte)(96 + ((i / 16) % 16));
            if (grid[x, y] == 0)
            {
                x++;
            }

            var spawn = new MonsterSpawnArea
            {
                GameMap = map.Definition,
                MonsterDefinition = definition,
                X1 = x,
                X2 = x,
                Y1 = y,
                Y2 = y,
                MaximumHealthOverride = 100,
            };
            var monster = monsters[i] = new(
                spawn,
                definition,
                map,
                NullDropGenerator.Instance,
                new MeasuredAi(),
                game.PlugInManager,
                game.PathFinderPool);
            monster.Initialize();
            await map.AddAsync(monster).ConfigureAwait(false);
            monster.OnSpawn();
        }

        try
        {
            await Task.Delay(1500).ConfigureAwait(false);
            GC.Collect(2, GCCollectionMode.Forced, blocking: true);
            GC.WaitForPendingFinalizers();
            bool[] seen = new bool[200];
            int[] collections = [GC.CollectionCount(0), GC.CollectionCount(1), GC.CollectionCount(2)];
            var baseline = GC.GetTotalAllocatedBytes(precise: true);
            _ticks = _hits = _paths = 0;
            allocationSamples?.Begin();
            Volatile.Write(ref _recording, 1);
            int moves = 0;
            long timerDelta = Timer.ActiveCount - initialTimers;
            var stamp = Stopwatch.GetTimestamp();
            var seconds = int.TryParse(Environment.GetEnvironmentVariable("OPENMU_SPATIAL_SECONDS"), out var configured)
                ? Math.Clamp(configured, 2, 60)
                : 6;
            while (Stopwatch.GetElapsedTime(stamp).TotalSeconds < seconds)
            {
                int i = moves % fighters.Length;
                seen[i] = true;
                int round = moves / fighters.Length;
                var target = new Point((byte)(96 + ((i + 1 + round) % 16)), (byte)(96 + (((i / 16) + round) % 16)));
                await map.MoveAsync(fighters[i], target, fighters[i].MoveLock, MoveType.Instant).ConfigureAwait(false);
                if (++moves % 20 == 0)
                {
                    var wait = TimeSpan.FromSeconds(moves / 2000.0) - Stopwatch.GetElapsedTime(stamp);
                    if (wait >= TimeSpan.FromMilliseconds(1))
                    {
                        await Task.Delay(wait).ConfigureAwait(false);
                    }
                }
            }

            Volatile.Write(ref _recording, 0);
            var elapsed = Stopwatch.GetElapsedTime(stamp);
            long total = GC.GetTotalAllocatedBytes(precise: true) - baseline;
            allocationSamples?.End();
            int[] deltas =
            [
                GC.CollectionCount(0) - collections[0],
                GC.CollectionCount(1) - collections[1],
                GC.CollectionCount(2) - collections[2],
            ];
            int n = Math.Min(_ticks, samples.Length);
            Array.Sort(samples, 0, n);
            Array.Sort(lateness, 0, n);
            var memory = GC.GetGCMemoryInfo();
            static double Micros(long ticks) => ticks * (1e6 / Stopwatch.Frequency);
            TestContext.Progress.WriteLine(
                $"DENSE seconds={elapsed.TotalSeconds:F2} monsters=3000 movers={seen.Count(s => s)} "
                + $"moves={moves} ticks={n} paths={_paths} mockHits={_hits} ticksPerSec={n / elapsed.TotalSeconds:F1} "
                + $"serviceP50us={Micros(samples[n / 2]):F2} serviceP99us={Micros(samples[n * 99 / 100]):F2} "
                + $"overrunP99us={Micros(lateness[n * 99 / 100]):F2} activeTimerDelta={timerDelta} "
                + $"allocatedBytes={total} bytesPerTick={total / (double)n:F1} GC012={string.Join("/", deltas)} "
                + $"heapAfterGC012={memory.GenerationInfo[0].SizeAfterBytes}/"
                + $"{memory.GenerationInfo[1].SizeAfterBytes}/{memory.GenerationInfo[2].SizeAfterBytes}");
            Assert.That(n, Is.GreaterThan(0));
            Assert.That(_hits, Is.GreaterThan(0));
        }
        finally
        {
            await map.AiScheduler.StopAsync().ConfigureAwait(false);
            foreach (var monster in monsters)
            {
                if (monster is not null)
                {
                    await monster.DisposeAsync().ConfigureAwait(false);
                }
            }

            (game as IDisposable)?.Dispose();
        }
    }

    private static int PathLength(PathFinder finder, Point start, Point end, byte[,] grid)
    {
        if (FindPrefix is { } prefix)
        {
            Span<PathResultNode> first = stackalloc PathResultNode[16];
            return prefix(finder, start, end, grid, false, first, default);
        }

        return finder.FindPath(start, end, grid, false)?.Count ?? -1;
    }

    /// <summary>
    /// Runtime allocation ticks are samples attributed by allocation heap, not exact per-generation counters.
    /// </summary>
    private sealed class AllocationSamples : EventListener
    {
        private readonly long[] _bytes = new long[3];
        private int _enabled;
        private int _events;

        internal void Begin() => Volatile.Write(ref this._enabled, 1);

        internal void End()
        {
            Volatile.Write(ref this._enabled, 0);
            TestContext.Progress.WriteLine(
                $"GC_ALLOCATION_TICKS events={this._events} estimatedSOH={this._bytes[0]} "
                + $"estimatedLOH={this._bytes[1]} estimatedPOH={this._bytes[2]}");
        }

        protected override void OnEventSourceCreated(EventSource source)
        {
            if (source.Name == "Microsoft-Windows-DotNETRuntime")
            {
                this.EnableEvents(source, EventLevel.Verbose, (EventKeywords)1);
            }
        }

        protected override void OnEventWritten(EventWrittenEventArgs e)
        {
            if (Volatile.Read(ref this._enabled) == 0
                || e.EventId != 10
                || e.PayloadNames is null
                || e.Payload is null)
            {
                return;
            }

            int pos = e.PayloadNames.IndexOf("AllocationAmount64");
            int kindPos = e.PayloadNames.IndexOf("AllocationKind");
            if (pos < 0 || kindPos < 0)
            {
                return;
            }

            int kind = Convert.ToInt32(e.Payload[kindPos]);
            if ((uint)kind < 3)
            {
                Interlocked.Add(ref this._bytes[kind], Convert.ToInt64(e.Payload[pos]));
                Interlocked.Increment(ref this._events);
            }
        }
    }

    private sealed class MeasuredAi : BasicMonsterIntelligence
    {
        [ThreadStatic]
        private static PathFinder? _localFinder;
        private long _previous;

        protected override async ValueTask<bool> CanAttackAsync()
        {
            long begin = Stopwatch.GetTimestamp();
            long gap = begin - this._previous;
            this._previous = begin;
            bool found = false;
            bool hit = false;
            if (await this.SearchNextTargetAsync().ConfigureAwait(false) is { } target)
            {
                var finder = _localFinder ??= new(new ScopedGridNetwork());
                found = PathLength(
                    finder,
                    this.Monster.Position,
                    target.Position,
                    this.Monster.CurrentMap.Terrain.AIgrid) >= 0;
                await target.AttackByAsync(this.Monster, null, false).ConfigureAwait(false);
                hit = true;
            }

            if (Volatile.Read(ref _recording) != 0
                && _samples is { } samples
                && _lateness is { } lateness)
            {
                int index = Interlocked.Increment(ref _ticks) - 1;
                if (index < samples.Length)
                {
                    samples[index] = Stopwatch.GetTimestamp() - begin;
                    lateness[index] = Math.Max(0, gap - (Stopwatch.Frequency / 4));
                }

                if (found)
                {
                    Interlocked.Increment(ref _paths);
                }

                if (hit)
                {
                    Interlocked.Increment(ref _hits);
                }
            }

            return false;
        }
    }

    internal sealed class Fighter
        : IAttackable, IAttacker, IWorldObserver, IBucketMapObserver, IHasBucketInformation, ISupportIdUpdate
    {
        private static readonly EmptyViews Views = new();
        private readonly ObserverToWorldViewAdapter _adapter;

        internal Fighter(GameMap map, Point position, int range)
        {
            this.CurrentMap = map;
            this.Position = position;
            this._adapter = new(this, range);
        }

        public event EventHandler<DeathInformation>? Died
        {
            add
            {
            }

            remove
            {
            }
        }

        public ushort Id { get; set; }

        public GameMap CurrentMap { get; }

        public Point Position { get; set; }

        public Bucket<ILocateable>? NewBucket { get; set; }

        public Bucket<ILocateable>? OldBucket { get; set; }

        public IAttributeSystem Attributes => throw new NotSupportedException();

        public MagicEffectsList MagicEffectList => throw new NotSupportedException();

        public ComboStateMachine? ComboState => null;

        public bool IsAlive => true;

        public bool IsTeleporting { get; set; }

        public DeathInformation? LastDeath => null;

        public ILogger Logger => NullLogger.Instance;

        public ICustomPlugInContainer<IViewPlugIn> ViewPlugIns => Views;

        public int InfoRange => this._adapter.InfoRange;

        public IList<Bucket<ILocateable>> ObservingBuckets => this._adapter.ObservingBuckets;

        internal AsyncLock MoveLock { get; } = new();

        internal Func<ILocateable, ValueTask>? BeforeAdd { get; set; }

        public async ValueTask LocateableAddedAsync(ILocateable item)
        {
            if (this.BeforeAdd is { } before)
            {
                await before(item).ConfigureAwait(false);
            }

            await this._adapter.LocateableAddedAsync(item).ConfigureAwait(false);
        }

        public ValueTask LocateableRemovedAsync(ILocateable item)
            => this._adapter.LocateableRemovedAsync(item);

        public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> items)
            => this._adapter.NewLocateablesInScopeAsync(items);

        public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> items)
            => this._adapter.LocateablesOutOfScopeAsync(items);

        public ValueTask<HitInfo?> AttackByAsync(
            IAttacker attacker,
            SkillEntry? skill,
            bool isCombo,
            double damageFactor = 1.0,
            bool? isFinalStreakHit = null)
            => ValueTask.FromResult<HitInfo?>(null);

        public ValueTask ReflectDamageAsync(IAttacker reflector, uint damage) => ValueTask.CompletedTask;

        public ValueTask ApplyPoisonDamageAsync(IAttacker attacker, uint damage) => ValueTask.CompletedTask;

        public ValueTask ApplyBleedingDamageAsync(IAttacker attacker, uint damage) => ValueTask.CompletedTask;

        public ValueTask KillInstantlyAsync() => ValueTask.CompletedTask;
    }

    private sealed class EmptyViews : ICustomPlugInContainer<IViewPlugIn>
    {
        public T? GetPlugIn<T>()
            where T : class, IViewPlugIn => null;
    }
}
