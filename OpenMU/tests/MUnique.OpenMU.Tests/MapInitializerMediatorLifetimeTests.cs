// <copyright file="MapInitializerMediatorLifetimeTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections;
using System.Reflection;
using System.Runtime.CompilerServices;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.BasicModel;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using ExitGate = MUnique.OpenMU.Persistence.BasicModel.ExitGate;
using GameConfiguration = MUnique.OpenMU.Persistence.BasicModel.GameConfiguration;
using GameMapDefinition = MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition;
using ItemStorage = MUnique.OpenMU.Persistence.BasicModel.ItemStorage;
using MiniGameDefinition = MUnique.OpenMU.Persistence.BasicModel.MiniGameDefinition;
using MonsterDefinition = MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition;
using MonsterSpawnArea = MUnique.OpenMU.Persistence.BasicModel.MonsterSpawnArea;

/// <summary>
/// Deterministic tests verifying that <see cref="MapInitializer"/> binds mediator registrations to
/// <see cref="GameMap"/> and <see cref="NonPlayerCharacter"/> lifetimes and avoids duplicate spawns.
/// </summary>
[TestFixture]
public class MapInitializerMediatorLifetimeTests
{
    /// <summary>
    /// Verifies that a disposed regular map and its NPCs are collected by GC while the mediator remains rooted.
    /// </summary>
    [Test]
    public async Task DisposedRegularMapAndNpcs_AreCollectedWhileMediatorRemainsRootedAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var (mapRef, npcRefs) = await CreateAndDisposeRegularMapGraphAsync(mediator);

        ForceFullGc();

        Assert.That(mapRef.TryGetTarget(out _), Is.False, "Disposed GameMap should be garbage collected.");
        foreach (var npcRef in npcRefs)
        {
            Assert.That(npcRef.TryGetTarget(out _), Is.False, "Disposed NonPlayerCharacter should be garbage collected.");
        }

        Assert.That(GetMediatorCount(mediator, "_registrations"), Is.EqualTo(0));
        Assert.That(GetMediatorCount(mediator, "_createRegistrations"), Is.EqualTo(0));
        GC.KeepAlive(mediator);
    }

    /// <summary>
    /// Verifies that <see cref="GameContext.RemoveMiniGameAsync"/> releases mini-game maps and NPCs for GC.
    /// </summary>
    [Test]
    public async Task RemoveMiniGameAsync_AllowsMiniGameMapAndNpcGcWhileMediatorRemainsRootedAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var (gameContext, miniGameDef) = CreateGameContextWithMiniGame(mediator);
        try
        {
            var (mapRef, npcRef) = CreateAndRemoveMiniGameSync(gameContext, miniGameDef);

            ForceFullGc();

            Assert.That(mapRef.TryGetTarget(out _), Is.False, "Removed mini-game GameMap should be garbage collected.");
            Assert.That(npcRef.TryGetTarget(out _), Is.False, "Removed mini-game NPC should be garbage collected.");
            Assert.That(GetMediatorCount(mediator, "_createRegistrations"), Is.EqualTo(1));
        }
        finally
        {
            await gameContext.DisposeAsync();
        }

        Assert.That(GetMediatorCount(mediator, "_createRegistrations"), Is.EqualTo(0));
        Assert.That(GetMediatorCount(mediator, "_registrations"), Is.EqualTo(0));
        GC.KeepAlive(mediator);
    }

    /// <summary>
    /// Verifies that disposing a <see cref="MiniGameContext"/> directly releases its map and NPC for GC.
    /// </summary>
    [Test]
    public async Task MiniGameContextDisposeAsync_AllowsMiniGameMapAndNpcGcWhileMediatorRemainsRootedAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var (gameContext, miniGameDef) = CreateGameContextWithMiniGame(mediator);
        try
        {
            var (mapRef, npcRef) = CreateAndDisposeMiniGameSync(gameContext, miniGameDef);

            ForceFullGc();

            Assert.That(mapRef.TryGetTarget(out _), Is.False, "Disposed mini-game GameMap should be garbage collected.");
            Assert.That(npcRef.TryGetTarget(out _), Is.False, "Disposed mini-game NPC should be garbage collected.");
            Assert.That(GetMediatorCount(mediator, "_createRegistrations"), Is.EqualTo(1));
        }
        finally
        {
            await gameContext.DisposeAsync();
        }

        Assert.That(GetMediatorCount(mediator, "_createRegistrations"), Is.EqualTo(0));
        Assert.That(GetMediatorCount(mediator, "_registrations"), Is.EqualTo(0));
        GC.KeepAlive(mediator);
    }

    /// <summary>
    /// Verifies that disposing a merchant NPC and a non-attackable NPC unregisters their handlers and allows GC.
    /// </summary>
    [Test]
    public async Task DisposedMerchantAndPlainNpc_UnregisterHandlersAndAreCollectedAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var (config, mapDef) = CreateBasicMapConfig();
        var mapInitializer = CreateMapInitializer(config, mediator);
        var map = mapInitializer.CreateGameMap(mapDef);
        try
        {
            var (merchantRef, plainNpcRef) = await SpawnAndDisposeMerchantAndPlainNpcAsync(mapInitializer, map, mapDef);

            ForceFullGc();

            Assert.That(merchantRef.TryGetTarget(out _), Is.False, "Disposed MerchantNpc should be garbage collected.");
            Assert.That(plainNpcRef.TryGetTarget(out _), Is.False, "Disposed NonPlayerCharacter should be garbage collected.");
            Assert.That(GetMediatorCount(mediator, "_registrations"), Is.EqualTo(0));
        }
        finally
        {
            await map.DisposeAsync();
        }

        GC.KeepAlive(mediator);
    }

    /// <summary>
    /// Verifies that adding a new <see cref="MonsterSpawnArea"/> after map disposal does not spawn onto it.
    /// </summary>
    [Test]
    public async Task AddingMonsterSpawnAreaAfterMapDisposal_DoesNotSpawnIntoDisposedMapAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var (config, mapDef) = CreateBasicMapConfig();
        var mapInitializer = CreateMapInitializer(config, mediator);
        var map = mapInitializer.CreateGameMap(mapDef);

        await mapInitializer.InitializeStateAsync(map);
        await map.DisposeAsync();

        var lateArea = CreateSpawnArea(mapDef, CreateMonsterDefinition(NpcObjectKind.Monster, "LateBull"), 10, 10);
        mapDef.MonsterSpawns.Add(lateArea);

        await mediator.HandleConfigurationAddedAsync(typeof(MonsterSpawnArea), lateArea.GetId(), lateArea);

        Assert.That(map.GetNpcsInRange(new Point(10, 10), 20), Is.Empty);
        Assert.That(GetMediatorCount(mediator, "_createRegistrations"), Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that swapping <see cref="MonsterSpawnArea.MonsterDefinition"/> three consecutive times
    /// maintains a constant NPC count of [1, 1, 1, 1] instead of doubling exponentially.
    /// </summary>
    [Test]
    public async Task SwappingMonsterDefinitionThreeTimes_MaintainsConstantNpcCountAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var (config, mapDef) = CreateBasicMapConfig();
        var def0 = CreateMonsterDefinition(NpcObjectKind.Monster, "Spider");
        var def1 = CreateMonsterDefinition(NpcObjectKind.Monster, "BudgeDragon");
        var def2 = CreateMonsterDefinition(NpcObjectKind.Monster, "BullFighter");
        var def3 = CreateMonsterDefinition(NpcObjectKind.Monster, "Hound");

        var area = CreateSpawnArea(mapDef, def0, 10, 10);
        mapDef.MonsterSpawns.Add(area);

        var mapInitializer = CreateMapInitializer(config, mediator);
        var map = mapInitializer.CreateGameMap(mapDef);
        try
        {
            var (counts, replacedRefs) = RunDefinitionSwapsSync(mapInitializer, map, mediator, area, [def1, def2, def3]);

            Assert.That(counts, Is.EqualTo(new[] { 1, 1, 1, 1 }));
            var finalNpc = map.GetNpcsInRange(new Point(10, 10), 20).Single();
            Assert.That(finalNpc.Definition, Is.SameAs(def3));

            ForceFullGc();
            foreach (var oldRef in replacedRefs)
            {
                Assert.That(oldRef.TryGetTarget(out _), Is.False, "Replaced NPC should be garbage collected.");
            }
        }
        finally
        {
            await map.DisposeAsync();
        }

        GC.KeepAlive(mediator);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static (List<int> Counts, List<WeakReference<NonPlayerCharacter>> ReplacedRefs) RunDefinitionSwapsSync(
        MapInitializer mapInitializer,
        GameMap map,
        ConfigurationChangeMediator mediator,
        MonsterSpawnArea area,
        MonsterDefinition[] nextDefinitions)
    {
        return RunDefinitionSwapsAsync(mapInitializer, map, mediator, area, nextDefinitions).GetAwaiter().GetResult();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async Task<(List<int> Counts, List<WeakReference<NonPlayerCharacter>> ReplacedRefs)>
        RunDefinitionSwapsAsync(
            MapInitializer mapInitializer,
            GameMap map,
            ConfigurationChangeMediator mediator,
            MonsterSpawnArea area,
            MonsterDefinition[] nextDefinitions)
    {
        await mapInitializer.InitializeStateAsync(map);
        var counts = new List<int> { map.GetNpcsInRange(new Point(10, 10), 20).Count };
        var replacedRefs = new List<WeakReference<NonPlayerCharacter>>();

        foreach (var nextDef in nextDefinitions)
        {
            replacedRefs.Add(CaptureCurrentSingleNpcWeakRef(map));
            area.MonsterDefinition = nextDef;
            await mediator.HandleConfigurationChangedAsync(typeof(MonsterSpawnArea), area.GetId(), area);
            counts.Add(map.GetNpcsInRange(new Point(10, 10), 20).Count);
        }

        return (counts, replacedRefs);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async Task<(WeakReference<GameMap> MapRef, WeakReference<NonPlayerCharacter>[] NpcRefs)>
        CreateAndDisposeRegularMapGraphAsync(ConfigurationChangeMediator mediator)
    {
        var contextProvider = new InMemoryPersistenceContextProvider();
        var (config, mapDef) = CreateBasicMapConfig();

        var monsterDef = CreateMonsterDefinition(NpcObjectKind.Monster, "Spider");
        var merchantDef = CreateMonsterDefinition(NpcObjectKind.PassiveNpc, "Hanzo");
        merchantDef.MerchantStore = new ItemStorage { Id = Guid.NewGuid() };
        var plainNpcDef = CreateMonsterDefinition(NpcObjectKind.PassiveNpc, "Messenger");

        mapDef.MonsterSpawns.Add(CreateSpawnArea(mapDef, monsterDef, 10, 10));
        mapDef.MonsterSpawns.Add(CreateSpawnArea(mapDef, merchantDef, 12, 12));
        mapDef.MonsterSpawns.Add(CreateSpawnArea(mapDef, plainNpcDef, 14, 14));

        var mapInitializer = new MapInitializer(
            config,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            mediator);
        var plugInManager = new PlugInManager([], NullLoggerFactory.Instance, null, null);
        var gameContext = new GameContext(
            config,
            contextProvider,
            mapInitializer,
            NullLoggerFactory.Instance,
            plugInManager,
            NullDropGenerator.Instance,
            mediator);
        mapInitializer.PlugInManager = gameContext.PlugInManager;
        mapInitializer.PathFinderPool = gameContext.PathFinderPool;

        var map = (await gameContext.GetMapAsync(0))!;
        var npcs = map.GetNpcsInRange(new Point(12, 12), 20);
        Assert.That(npcs.Count, Is.EqualTo(3));

        var mapRef = new WeakReference<GameMap>(map);
        var npcRefs = npcs.Select(n => new WeakReference<NonPlayerCharacter>(n)).ToArray();

        await gameContext.DisposeAsync();
        return (mapRef, npcRefs);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static (WeakReference<GameMap> MapRef, WeakReference<NonPlayerCharacter> NpcRef)
        CreateAndRemoveMiniGameSync(GameContext gameContext, MiniGameDefinition miniGameDef)
    {
        return CreateAndTeardownMiniGameAsync(gameContext, miniGameDef, removeViaContext: true).GetAwaiter().GetResult();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static (WeakReference<GameMap> MapRef, WeakReference<NonPlayerCharacter> NpcRef)
        CreateAndDisposeMiniGameSync(GameContext gameContext, MiniGameDefinition miniGameDef)
    {
        return CreateAndTeardownMiniGameAsync(gameContext, miniGameDef, removeViaContext: false).GetAwaiter().GetResult();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async Task<(WeakReference<GameMap> MapRef, WeakReference<NonPlayerCharacter> NpcRef)>
        CreateAndTeardownMiniGameAsync(GameContext gameContext, MiniGameDefinition miniGameDef, bool removeViaContext)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(gameContext);
        var miniGame = await gameContext.GetMiniGameAsync(miniGameDef, player);
        var map = miniGame.Map;
        var npc = map.GetNpcsInRange(new Point(10, 10), 20).Single();

        var mapRef = new WeakReference<GameMap>(map);
        var npcRef = new WeakReference<NonPlayerCharacter>(npc);

        if (removeViaContext)
        {
            await gameContext.RemoveMiniGameAsync(miniGame);
        }
        else
        {
            await miniGame.DisposeAsync();
        }

        await player.DisposeAsync();
        return (mapRef, npcRef);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async Task<(WeakReference<NonPlayerCharacter> MerchantRef, WeakReference<NonPlayerCharacter> PlainRef)>
        SpawnAndDisposeMerchantAndPlainNpcAsync(
            MapInitializer mapInitializer,
            GameMap map,
            GameMapDefinition mapDef)
    {
        var merchantDef = CreateMonsterDefinition(NpcObjectKind.PassiveNpc, "Lumen");
        merchantDef.MerchantStore = new ItemStorage { Id = Guid.NewGuid() };
        var plainDef = CreateMonsterDefinition(NpcObjectKind.PassiveNpc, "ElfSoldier");

        var merchantArea = CreateSpawnArea(mapDef, merchantDef, 10, 10);
        var plainArea = CreateSpawnArea(mapDef, plainDef, 12, 12);

        var merchant = (await mapInitializer.InitializeSpawnAsync(0, map, merchantArea))!;
        var plainNpc = (await mapInitializer.InitializeSpawnAsync(0, map, plainArea))!;

        var merchantRef = new WeakReference<NonPlayerCharacter>(merchant);
        var plainRef = new WeakReference<NonPlayerCharacter>(plainNpc);

        await merchant.DisposeAsync();
        await plainNpc.DisposeAsync();
        return (merchantRef, plainRef);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference<NonPlayerCharacter> CaptureCurrentSingleNpcWeakRef(GameMap map)
    {
        var npc = map.GetNpcsInRange(new Point(10, 10), 20).Single();
        return new WeakReference<NonPlayerCharacter>(npc);
    }

    private static (GameContext Context, MiniGameDefinition MiniGameDef) CreateGameContextWithMiniGame(
        ConfigurationChangeMediator mediator)
    {
        var contextProvider = new InMemoryPersistenceContextProvider();
        var (config, baseMapDef) = CreateBasicMapConfig();

        var miniGameMapDef = new GameMapDefinition
        {
            Id = Guid.NewGuid(),
            Number = 11,
            Name = "BloodCastleTest",
            TerrainData = new byte[ushort.MaxValue + 3],
            SafezoneMap = baseMapDef,
        };
        var monsterDef = CreateMonsterDefinition(NpcObjectKind.Monster, "Skeleton");
        miniGameMapDef.MonsterSpawns.Add(CreateSpawnArea(miniGameMapDef, monsterDef, 10, 10));
        config.Maps.Add(miniGameMapDef);

        var miniGameDef = new MiniGameDefinition
        {
            Id = Guid.NewGuid(),
            Name = "Blood Castle 1",
            Type = MiniGameType.BloodCastle,
            Entrance = new ExitGate
            {
                Map = miniGameMapDef,
                X1 = 10,
                X2 = 10,
                Y1 = 10,
                Y2 = 10,
            },
            EnterDuration = TimeSpan.FromMinutes(5),
            GameDuration = TimeSpan.FromMinutes(15),
            ExitDuration = TimeSpan.FromMinutes(1),
            MaximumPlayerCount = 10,
        };
        config.MiniGameDefinitions.Add(miniGameDef);

        var mapInitializer = new MapInitializer(
            config,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            mediator);
        var plugInManager = new PlugInManager([], NullLoggerFactory.Instance, null, null);
        var gameContext = new GameContext(
            config,
            contextProvider,
            mapInitializer,
            NullLoggerFactory.Instance,
            plugInManager,
            NullDropGenerator.Instance,
            mediator);
        mapInitializer.PlugInManager = gameContext.PlugInManager;
        mapInitializer.PathFinderPool = gameContext.PathFinderPool;

        return (gameContext, miniGameDef);
    }

    private static (GameConfiguration Config, GameMapDefinition MapDef) CreateBasicMapConfig()
    {
        var config = new GameConfiguration
        {
            Id = Guid.NewGuid(),
            MaximumLevel = 400,
            MaximumMasterLevel = 200,
            MaximumPartySize = 5,
            RecoveryInterval = int.MaxValue,
            MaximumInventoryMoney = int.MaxValue,
            ItemDropDuration = TimeSpan.FromMinutes(1),
        };

        var mapDef = new GameMapDefinition
        {
            Id = Guid.NewGuid(),
            Number = 0,
            Name = "Lorencia",
            TerrainData = new byte[ushort.MaxValue + 3],
        };
        config.Maps.Add(mapDef);
        return (config, mapDef);
    }

    private static MapInitializer CreateMapInitializer(GameConfiguration config, ConfigurationChangeMediator mediator)
    {
        return new MapInitializer(
            config,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            mediator)
        {
            PlugInManager = new PlugInManager([], NullLoggerFactory.Instance, null, null),
            PathFinderPool = new LimitedObjectPool<PathFinder>(new PathFinderPoolingPolicy()),
        };
    }

    private static MonsterDefinition CreateMonsterDefinition(NpcObjectKind kind, string designation)
    {
        return new MonsterDefinition
        {
            Id = Guid.NewGuid(),
            ObjectKind = kind,
            Designation = designation,
            RespawnDelay = TimeSpan.FromSeconds(10),
        };
    }

    private static MonsterSpawnArea CreateSpawnArea(
        GameMapDefinition mapDef,
        MonsterDefinition monsterDef,
        byte x,
        byte y)
    {
        return new MonsterSpawnArea
        {
            Id = Guid.NewGuid(),
            GameMap = mapDef,
            MonsterDefinition = monsterDef,
            Quantity = 1,
            SpawnTrigger = SpawnTrigger.Automatic,
            X1 = x,
            X2 = x,
            Y1 = y,
            Y2 = y,
        };
    }

    private static void ForceFullGc()
    {
        for (int i = 0; i < 3; i++)
        {
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Aggressive, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
        }
    }

    private static int GetMediatorCount(ConfigurationChangeMediator mediator, string fieldName)
    {
        var field = typeof(ConfigurationChangeMediator).GetField(fieldName, BindingFlags.Instance | BindingFlags.NonPublic);
        Assert.That(field, Is.Not.Null);
        return ((ICollection)field!.GetValue(mediator)!).Count;
    }
}
