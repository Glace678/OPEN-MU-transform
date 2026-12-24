// <copyright file="SpatialQuerySnapshotTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections.Concurrent;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>
/// Unit tests verifying lock-free snapshot queries, cross-bucket reference deduplication,
/// bucket-order parity, and single-pass <see cref="AreaSkillAttackAction"/> target filtering.
/// </summary>
[TestFixture]
public class SpatialQuerySnapshotTests
{
    private const byte ChunkSize = 8;

    /// <summary>
    /// Verifies that <see cref="BucketAreaOfInterestManager.GetInRange(Point, int)"/> and the typed
    /// overload complete without acquiring <see cref="BucketAreaOfInterestManager.Gate"/>.
    /// </summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task GetInRange_DoesNotAcquireGateLockAsync()
    {
        var manager = new BucketAreaOfInterestManager(ChunkSize);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), ChunkSize);
        var target = new RecordingTarget(1, map, new Point(40, 40), new AttributeSystem([], [], []), new MagicEffectsList(null!));
        await manager.AddObjectAsync(target).ConfigureAwait(false);

        lock (manager.Gate)
        {
            var untypedTask = Task.Run(() => manager.GetInRange(new Point(40, 40), 4).ToList());
            var typedTask = Task.Run(() => manager.GetInRange<IAttackable>(new Point(40, 40), 4));

            var untyped = untypedTask.WaitAsync(TimeSpan.FromSeconds(2)).GetAwaiter().GetResult();
            var typed = typedTask.WaitAsync(TimeSpan.FromSeconds(2)).GetAwaiter().GetResult();

            Assert.That(untyped, Is.EqualTo(new ILocateable[] { target }));
            Assert.That(typed, Is.EqualTo(new IAttackable[] { target }));
        }
    }

    /// <summary>
    /// Verifies that <see cref="BucketMap{T}.GetInRange"/> deduplicates identical object references
    /// across adjacent buckets in both the linear and hash-set deduplication paths.
    /// </summary>
    [Test]
    public void BucketMap_GetInRange_DeduplicatesAcrossBucketsForSmallAndLargeResultSets()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), ChunkSize);
        var bucketMap = new BucketMap<ILocateable>(0x100, true, 4, ChunkSize);
        var attrs = new AttributeSystem([], [], []);
        var effects = new MagicEffectsList(null!);

        var shared = new RecordingTarget(1, map, new Point(39, 40), attrs, effects);
        var second = new RecordingTarget(2, map, new Point(41, 40), attrs, effects);
        bucketMap[new Point(39, 40)].Insert(shared);
        bucketMap[new Point(41, 40)].Insert(shared);
        bucketMap[new Point(41, 40)].Insert(second);

        var smallUntyped = bucketMap.GetInRange(new Point(40, 40), 4).ToList();
        var smallTyped = bucketMap.GetInRange<IAttackable>(new Point(40, 40), 4);
        Assert.That(smallUntyped, Is.EqualTo(new ILocateable[] { shared, second }));
        Assert.That(smallTyped, Is.EqualTo(new IAttackable[] { shared, second }));
        Assert.That(bucketMap.GetInRange<IAttackable>(new Point(40, 40), -1), Is.Empty);

        var largeBucketMap = new BucketMap<ILocateable>(0x100, true, 4, ChunkSize);
        var firstBucketTargets = new List<RecordingTarget>();
        for (int i = 0; i < 40; i++)
        {
            var item = new RecordingTarget(i, map, new Point(39, 40), attrs, effects);
            firstBucketTargets.Add(item);
            largeBucketMap[new Point(39, 40)].Insert(item);
        }

        var extraInSecondBucket = new RecordingTarget(99, map, new Point(41, 40), attrs, effects);
        largeBucketMap[new Point(41, 40)].Insert(firstBucketTargets[5]);
        largeBucketMap[new Point(41, 40)].Insert(firstBucketTargets[35]);
        largeBucketMap[new Point(41, 40)].Insert(extraInSecondBucket);

        var largeResult = largeBucketMap.GetInRange<IAttackable>(new Point(40, 40), 4);
        Assert.That(largeResult, Has.Count.EqualTo(41));
        Assert.That(largeResult.Distinct(ReferenceEqualityComparer.Instance).Count(), Is.EqualTo(41));
        Assert.That(largeResult[^1], Is.SameAs(extraInSecondBucket));
    }

    /// <summary>
    /// Verifies that concurrent movement across bucket boundaries during multi-bucket queries
    /// never produces duplicate object references.
    /// </summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task ConcurrentCrossBucketMoves_NeverYieldDuplicateReferencesAsync()
    {
        var manager = new BucketAreaOfInterestManager(ChunkSize);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), ChunkSize);
        var attrs = new AttributeSystem([], [], []);
        var effects = new MagicEffectsList(null!);

        var movers = Enumerable.Range(0, 8)
            .Select(i => new RecordingTarget(i, map, new Point(39, 40), attrs, effects))
            .ToArray();
        var locks = movers.Select(_ => new AsyncLock()).ToArray();
        foreach (var mover in movers)
        {
            await manager.AddObjectAsync(mover).ConfigureAwait(false);
        }

        using var cts = new CancellationTokenSource();
        var moveTask = Task.Run(async () =>
        {
            var left = new Point(39, 40);
            var right = new Point(40, 40);
            for (int step = 0; step < 4000; step++)
            {
                int idx = step % movers.Length;
                var destination = (step / movers.Length) % 2 == 0 ? right : left;
                await manager.MoveObjectAsync(movers[idx], destination, locks[idx], MoveType.Teleport)
                    .ConfigureAwait(false);
            }
        });

        var queryTask = Task.Run(() =>
        {
            var seen = new HashSet<ILocateable>(ReferenceEqualityComparer.Instance);
            while (!moveTask.IsCompleted && !cts.IsCancellationRequested)
            {
                var result = manager.GetInRange<IAttackable>(new Point(40, 40), 4);
                seen.Clear();
                foreach (var item in result)
                {
                    Assert.That(seen.Add(item), Is.True, "Duplicate reference returned during cross-bucket move.");
                }
            }
        });

        await Task.WhenAll(moveTask, queryTask).WaitAsync(TimeSpan.FromSeconds(15)).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that <see cref="GameMap.GetAttackablesInRange"/>, <see cref="GameMap.GetNpcsInRange"/>,
    /// and <see cref="GameMap.GetDropsInRange"/> return exact elements in <c>x</c>-outer, <c>y</c>-inner
    /// bucket order with exact Chebyshev range checks.
    /// </summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task GameMap_TypedQueries_PreserveBucketOrderAndChebyshevBoundsAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromMinutes(1), ChunkSize);
        var attrs = new AttributeSystem([], [], []);
        var effects = new MagicEffectsList(null!);
        var npcDef = new MonsterDefinition { ObjectKind = NpcObjectKind.PassiveNpc };
        var spawnArea = new MonsterSpawnArea { GameMap = map.Definition, MonsterDefinition = npcDef };

        // Bucket grid for chunkSize=8 around center (40, 40) with range 4:
        // x buckets: 4 (32..39) then 5 (40..47); y buckets: 4 (32..39) then 5 (40..47).
        // Add in reverse bucket order to ensure bucket scan order drives output order.
        var atkB55 = new RecordingTarget(4, map, new Point(44, 44), attrs, effects);
        var atkB54 = new RecordingTarget(3, map, new Point(44, 36), attrs, effects);
        var atkB45 = new RecordingTarget(2, map, new Point(36, 44), attrs, effects);
        var atkB44 = new RecordingTarget(1, map, new Point(36, 36), attrs, effects);
        var atkOutOfRange = new RecordingTarget(5, map, new Point(45, 40), attrs, effects);

        var npcB55 = new NonPlayerCharacter(spawnArea, npcDef, map) { Position = new Point(42, 42) };
        var npcB44 = new NonPlayerCharacter(spawnArea, npcDef, map) { Position = new Point(38, 38) };
        var npcOut = new NonPlayerCharacter(spawnArea, npcDef, map) { Position = new Point(40, 45) };

        await using var dropMoneyB54 = new DroppedMoney(50, new Point(41, 39), map);
        await using var dropItemB45 = new DroppedItem(new Item(), new Point(39, 41), map, null, null);
        await using var dropOut = new DroppedMoney(25, new Point(35, 40), map);

        foreach (var obj in new ILocateable[]
                 {
                     atkB55, atkB54, atkB45, atkB44, atkOutOfRange,
                     npcB55, npcB44, npcOut,
                     dropMoneyB54, dropItemB45, dropOut,
                 })
        {
            await map.AddAsync(obj).ConfigureAwait(false);
        }

        var center = new Point(40, 40);
        var attackables = map.GetAttackablesInRange(center, 4);
        var npcs = map.GetNpcsInRange(center, 4);
        var drops = map.GetDropsInRange(center, 4);

        Assert.That(attackables, Is.EqualTo(new IAttackable[] { atkB44, atkB45, atkB54, atkB55 }));
        Assert.That(npcs, Is.EqualTo(new[] { npcB44, npcB55 }));
        Assert.That(drops, Is.EqualTo(new ILocateable[] { dropItemB45, dropMoneyB54 }));

        await npcB55.DisposeAsync().ConfigureAwait(false);
        await npcB44.DisposeAsync().ConfigureAwait(false);
        await npcOut.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that <see cref="AreaSkillAttackAction"/> single-pass target filtering preserves
    /// <c>extraTarget</c> precedence, bucket scan order, Euclidean target-area filtering, and
    /// eligibility exclusions (safezone, inactive, PvP, summoned monster).
    /// </summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task AreaSkillAttackAction_SinglePassFiltering_PreservesOrderAndExclusionsAsync()
    {
        var game = CreateGameContextWithSafezoneTile(safeX: 39, safeY: 39);
        game.Configuration.AreaSkillHitsPlayer = false;

        var caster = await CreatePlayerOnMapAsync(game, new Point(40, 40)).ConfigureAwait(false);
        var otherPlayer = await CreatePlayerOnMapAsync(game, new Point(41, 40)).ConfigureAwait(false);
        var map = caster.CurrentMap!;
        await LearnTargetAreaSkillAsync(caster).ConfigureAwait(false);

        var hitOrder = new ConcurrentQueue<int>();
        var attrs = caster.Attributes!;
        var effects = caster.MagicEffectList;

        // Bucket (4,4) at (38,38), Bucket (4,5) at (38,41), Bucket (5,4) at (41,38), Bucket (5,5) at (42,41).
        var validB44 = new RecordingTarget(10, map, new Point(38, 38), attrs, effects, hitOrder);
        var validB45 = new RecordingTarget(20, map, new Point(38, 41), attrs, effects, hitOrder);
        var validB54 = new RecordingTarget(30, map, new Point(41, 38), attrs, effects, hitOrder);
        var extraInLastBucket = new RecordingTarget(40, map, new Point(42, 41), attrs, effects, hitOrder);

        // Excluded targets:
        // (44, 44) is within Chebyshev range 8, but Euclidean distance from (40,40) is sqrt(32) = 5.657 >= 5.0.
        var outsideEuclidean = new RecordingTarget(50, map, new Point(44, 44), attrs, effects, hitOrder);
        var deadTarget = new RecordingTarget(60, map, new Point(41, 40), attrs, effects, hitOrder, isAlive: false);
        var safezoneTarget = new RecordingTarget(70, map, new Point(39, 39), attrs, effects, hitOrder);

        var summonDef = new MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition
        {
            ObjectKind = NpcObjectKind.Monster,
            AttackRange = 1,
            ViewRange = 6,
        };
        var summonSpawn = new MUnique.OpenMU.Persistence.BasicModel.MonsterSpawnArea
        {
            GameMap = map.Definition,
            MonsterDefinition = summonDef,
            X1 = 41,
            X2 = 41,
            Y1 = 41,
            Y2 = 41,
        };
        var summoned = new Monster(
            summonSpawn,
            summonDef,
            map,
            NullDropGenerator.Instance,
            new SummonedMonsterIntelligence(caster),
            game.PlugInManager,
            game.PathFinderPool);
        summoned.Initialize();
        summoned.Position = new Point(41, 41);

        foreach (var obj in new ILocateable[]
                 {
                     extraInLastBucket, validB54, validB45, validB44,
                     outsideEuclidean, deadTarget, safezoneTarget, summoned,
                 })
        {
            await map.AddAsync(obj).ConfigureAwait(false);
        }

        var action = new AreaSkillAttackAction();
        await action.AttackAsync(caster, extraInLastBucket.Id, 99, new Point(40, 40), rotation: 0)
            .ConfigureAwait(false);

        Assert.That(hitOrder.ToArray(), Is.EqualTo(new[] { 40, 10, 20, 30 }));
        Assert.That(otherPlayer.IsAlive, Is.True);

        await map.AiScheduler.StopAsync().ConfigureAwait(false);
        await summoned.DisposeAsync().ConfigureAwait(false);
        (game as IDisposable)?.Dispose();
    }

    private static GameContext CreateGameContextWithSafezoneTile(byte safeX, byte safeY)
    {
        var provider = new InMemoryPersistenceContextProvider();
        var ctx = provider.CreateNewContext();
        var config = ctx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        config.RecoveryInterval = int.MaxValue;
        config.ItemDropDuration = TimeSpan.FromMinutes(1);
        config.GlobalBaseAttributeValues.Add(
            ctx.CreateNew<ConstValueAttribute>(1, Stats.MoneyAmountRate, AggregateType.AddRaw));

        var mapDef = ctx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
        mapDef.Number = 0;
        mapDef.Name = "SnapshotTestMap";
        mapDef.TerrainData = new byte[ushort.MaxValue + 3];
        mapDef.TerrainData[3 + (safeY * 256) + safeX] = 0x01; // safezone flag
        var gate = ctx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.ExitGate>();
        gate.Map = mapDef;
        gate.X1 = 10;
        gate.X2 = 10;
        gate.Y1 = 10;
        gate.Y2 = 10;
        gate.IsSpawnGate = true;
        mapDef.ExitGates.Add(gate);
        config.Maps.Add(mapDef);

        var charClass = TransitionTestData.CreateClass(ctx, mapDef, false);
        config.CharacterClasses.Add(charClass);

        var mapInitializer = new MapInitializer(
            config,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            null);
        var game = new GameContext(
            config,
            provider,
            mapInitializer,
            NullLoggerFactory.Instance,
            new PlugInManager(null, NullLoggerFactory.Instance, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = game.PlugInManager;
        mapInitializer.PathFinderPool = game.PathFinderPool;
        return game;
    }

    private static async ValueTask<Player> CreatePlayerOnMapAsync(GameContext game, Point position)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        var mapDef = game.Configuration.Maps.First();
        var gate = new MUnique.OpenMU.Persistence.BasicModel.ExitGate
        {
            Map = mapDef,
            X1 = position.X,
            X2 = position.X,
            Y1 = position.Y,
            Y2 = position.Y,
        };
        await player.WarpToAsync(gate).ConfigureAwait(false);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        player.Attributes![Stats.MaximumMana] = 5000;
        player.Attributes[Stats.CurrentMana] = 5000;
        return player;
    }

    private static ValueTask LearnTargetAreaSkillAsync(Player caster)
    {
        var skill = new MUnique.OpenMU.Persistence.BasicModel.Skill
        {
            Number = 99,
            Name = "TargetAreaTestSkill",
            Range = 8,
            SkillType = SkillType.AreaSkillAutomaticHits,
            NumberOfHitsPerAttack = 1,
            AreaSkillSettings = new MUnique.OpenMU.Persistence.BasicModel.AreaSkillSettings
            {
                UseTargetAreaFilter = true,
                TargetAreaDiameter = 10f,
                MinimumNumberOfHitsPerTarget = 1,
                MaximumNumberOfHitsPerTarget = 1,
                HitChancePerDistanceMultiplier = 1.0f,
            },
        };
        return caster.SkillList!.AddLearnedSkillAsync(skill);
    }

    private sealed class RecordingTarget(
        int sequenceIndex,
        GameMap currentMap,
        Point initialPosition,
        IAttributeSystem attributes,
        MagicEffectsList magicEffects,
        ConcurrentQueue<int>? hitOrder = null,
        bool isAlive = true) : IAttackable, ISupportIdUpdate
    {
        public event EventHandler<DeathInformation>? Died
        {
            add { }
            remove { }
        }

        public ushort Id { get; set; }

        public GameMap? CurrentMap { get; } = currentMap;

        public Point Position { get; set; } = initialPosition;

        public IAttributeSystem Attributes { get; } = attributes;

        public MagicEffectsList MagicEffectList { get; } = magicEffects;

        public bool IsAlive => isAlive;

        public bool IsTeleporting => false;

        public DeathInformation? LastDeath => null;

        public ValueTask<HitInfo?> AttackByAsync(
            IAttacker attacker,
            SkillEntry? skill,
            bool isCombo,
            double damageFactor = 1.0,
            bool? isFinalStreakHit = null)
        {
            hitOrder?.Enqueue(sequenceIndex);
            return ValueTask.FromResult<HitInfo?>(new HitInfo(10, 0, DamageAttributes.Undefined));
        }

        public ValueTask ReflectDamageAsync(IAttacker reflector, uint damage) => ValueTask.CompletedTask;

        public ValueTask ApplyPoisonDamageAsync(IAttacker initialAttacker, uint damage) => ValueTask.CompletedTask;

        public ValueTask ApplyBleedingDamageAsync(IAttacker initialAttacker, uint damage) => ValueTask.CompletedTask;

        public ValueTask KillInstantlyAsync() => ValueTask.CompletedTask;
    }
}
