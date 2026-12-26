// <copyright file="BotNavigatorWarpBenchmarks.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Benchmarks;

using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.Persistence.BasicModel;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Benchmarks for <see cref="BotNavigator.TryWarpToBetterMapAsync(DateTime)"/> during warp cooldown
/// and off-cooldown on an optimal map across a realistic 55-map world configuration.
/// </summary>
[MemoryDiagnoser]
public class BotNavigatorWarpBenchmarks
{
    private const int MapCount = 55;
    private const int SpawnsPerMap = 15;
    private const int WarpableMapCount = 40;

    private BotNavigator _cooldownNavigator = null!;
    private BotNavigator _offCooldownNavigator = null!;
    private BotNavigator _masteredOffCooldownNavigator = null!;
    private OfflinePlayer _offCooldownPlayer = null!;
    private OfflinePlayer _masteredOffCooldownPlayer = null!;
    private DateTime _baseUtc;
    private int _tickCounter;

    /// <summary>
    /// Builds a 55-map world with 15 permanent monster spawns per map and initializes stationary bots.
    /// </summary>
    [GlobalSetup]
    public async Task SetupAsync()
    {
        this._baseUtc = new DateTime(2026, 6, 1, 12, 0, 0, DateTimeKind.Utc);
        var (gameContext, optimalMap) = CreateWorldConfiguration();

        (_, this._cooldownNavigator) = await CreateStationaryNavigatorAsync(
            gameContext,
            optimalMap,
            plainLevel: 350,
            isMasterClass: false,
            lastWarpUtc: this._baseUtc - TimeSpan.FromSeconds(30)).ConfigureAwait(false);

        (this._offCooldownPlayer, this._offCooldownNavigator) = await CreateStationaryNavigatorAsync(
            gameContext,
            optimalMap,
            plainLevel: 350,
            isMasterClass: false,
            lastWarpUtc: DateTime.MinValue).ConfigureAwait(false);

        (this._masteredOffCooldownPlayer, this._masteredOffCooldownNavigator) = await CreateStationaryNavigatorAsync(
            gameContext,
            optimalMap,
            plainLevel: 400,
            isMasterClass: true,
            lastWarpUtc: DateTime.MinValue).ConfigureAwait(false);
    }

    /// <summary>
    /// Stationary bot tick during the 3-minute warp cooldown.
    /// </summary>
    /// <returns>Whether a warp was performed.</returns>
    [Benchmark]
    public ValueTask<bool> CooldownTickAsync()
    {
        return this._cooldownNavigator.TryWarpToBetterMapAsync(this._baseUtc);
    }

    /// <summary>
    /// Stationary normal bot tick off cooldown on its optimal map (advancing 1 second per tick).
    /// </summary>
    /// <returns>Whether a warp was performed.</returns>
    [Benchmark]
    public ValueTask<bool> OffCooldownOptimalMapTickAsync()
    {
        var utcNow = this._baseUtc.AddSeconds(++this._tickCounter);
        this._offCooldownPlayer.LastAttackUtc = utcNow;
        return this._offCooldownNavigator.TryWarpToBetterMapAsync(utcNow);
    }

    /// <summary>
    /// Stationary mastered bot tick off cooldown on its optimal map (advancing 1 second per tick).
    /// </summary>
    /// <returns>Whether a warp was performed.</returns>
    [Benchmark]
    public ValueTask<bool> MasteredOffCooldownOptimalMapTickAsync()
    {
        var utcNow = this._baseUtc.AddSeconds(++this._tickCounter);
        this._masteredOffCooldownPlayer.LastAttackUtc = utcNow;
        return this._masteredOffCooldownNavigator.TryWarpToBetterMapAsync(utcNow);
    }

    private static (IGameContext GameContext, DataModel.Configuration.GameMapDefinition OptimalMap) CreateWorldConfiguration()
    {
        var config = new Persistence.BasicModel.GameConfiguration
        {
            Id = Guid.NewGuid(),
            MaximumLevel = 400,
            MinimumMonsterLevelForMasterExperience = 95,
            RecoveryInterval = int.MaxValue,
        };

        var characterClass = new Persistence.BasicModel.CharacterClass
        {
            Id = Guid.NewGuid(),
            Number = 1,
            Name = "Dark Knight",
            StatAttributes =
            {
                new Persistence.BasicModel.StatAttributeDefinition(Stats.Level, 1, false),
                new Persistence.BasicModel.StatAttributeDefinition(Stats.Resets, 0, false),
            },
        };
        config.CharacterClasses.Add(characterClass);

        DataModel.Configuration.GameMapDefinition? optimalMap = null;
        for (var mapIndex = 0; mapIndex < MapCount; mapIndex++)
        {
            var map = CreateMap((short)mapIndex);
            var baseMonsterLevel = Math.Min(120, 5 + (mapIndex * 2));
            for (var spawnIndex = 0; spawnIndex < SpawnsPerMap; spawnIndex++)
            {
                var monsterLevel = baseMonsterLevel + (spawnIndex % 5);
                var monster = CreateMonster(monsterLevel);
                map.MonsterSpawns.Add(new Persistence.BasicModel.MonsterSpawnArea
                {
                    Id = Guid.NewGuid(),
                    GameMap = map,
                    MonsterDefinition = monster,
                    Quantity = 10,
                    SpawnTrigger = SpawnTrigger.Automatic,
                });
            }

            config.Maps.Add(map);
            if (mapIndex < WarpableMapCount)
            {
                config.WarpList.Add(new Persistence.BasicModel.WarpInfo
                {
                    Id = Guid.NewGuid(),
                    Name = $"Warp_{mapIndex}",
                    LevelRequirement = Math.Min(350, mapIndex * 8),
                    Costs = 1000,
                    Gate = map.ExitGates.First(),
                });
                optimalMap = map;
            }
        }

        characterClass.HomeMap = config.Maps.First();
        var mapInitializer = new MapInitializer(config, new NullLogger<MapInitializer>(), NullDropGenerator.Instance, null);
        var gameContext = new GameContext(
            config,
            new InMemoryPersistenceContextProvider(),
            mapInitializer,
            new NullLoggerFactory(),
            new PlugInManager(null, new NullLoggerFactory(), null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = gameContext.PlugInManager;
        mapInitializer.PathFinderPool = gameContext.PathFinderPool;
        return (gameContext, optimalMap!);
    }

    private static async ValueTask<(OfflinePlayer Player, BotNavigator Navigator)> CreateStationaryNavigatorAsync(
        IGameContext gameContext,
        DataModel.Configuration.GameMapDefinition map,
        int plainLevel,
        bool isMasterClass,
        DateTime lastWarpUtc)
    {
        var player = new BotPlayer(gameContext);
        var characterClass = new Persistence.BasicModel.CharacterClass
        {
            Id = Guid.NewGuid(),
            Number = (byte)(isMasterClass ? 2 : 1),
            Name = isMasterClass ? "Blade Master" : "Dark Knight",
            IsMasterClass = isMasterClass,
            HomeMap = gameContext.Configuration.Maps.First(),
            StatAttributes =
            {
                new Persistence.BasicModel.StatAttributeDefinition(Stats.Level, 1, false),
                new Persistence.BasicModel.StatAttributeDefinition(Stats.Resets, 0, false),
            },
        };
        var character = new Persistence.BasicModel.Character
        {
            Id = Guid.NewGuid(),
            Name = $"BenchBot_{plainLevel}_{isMasterClass}",
            CharacterClass = characterClass,
            CurrentMap = map,
            Inventory = new Persistence.BasicModel.ItemStorage(),
        };
        var account = new Persistence.BasicModel.Account
        {
            Id = Guid.NewGuid(),
            LoginName = character.Name,
        };
        account.Characters.Add(character);
        player.Account = account;
        await player.SetSelectedCharacterAsync(character).ConfigureAwait(false);
        await player.WarpToAsync(map.ExitGates.First()).ConfigureAwait(false);
        player.Attributes![Stats.Level] = plainLevel;
        player.Attributes.AddElement(new SimpleElement(1000f, AggregateType.AddRaw), Stats.DefensePvm);
        player.Attributes.AddElement(new SimpleElement(2000f, AggregateType.AddRaw), Stats.MaximumHealth);
        player.Attributes.AddElement(new SimpleElement(1000f, AggregateType.AddRaw), Stats.MaximumPhysBaseDmg);
        player.Attributes.AddElement(new SimpleElement(1000f, AggregateType.AddRaw), Stats.MinimumPhysBaseDmg);
        player.Money = 1_000_000;
        player.LastAttackUtc = new DateTime(2026, 6, 1, 12, 0, 0, DateTimeKind.Utc);
        return (player, new BotNavigator(player) { LastWarpUtc = lastWarpUtc });
    }

    private static DataModel.Configuration.GameMapDefinition CreateMap(short number)
    {
        var map = new Persistence.BasicModel.GameMapDefinition
        {
            Id = Guid.NewGuid(),
            Number = number,
            Name = $"BenchMap_{number}",
            TerrainData = new byte[ushort.MaxValue + 3],
        };
        map.ExitGates.Add(new Persistence.BasicModel.ExitGate
        {
            Id = Guid.NewGuid(),
            Map = map,
            X1 = 10,
            Y1 = 10,
            X2 = 13,
            Y2 = 13,
            IsSpawnGate = true,
        });
        return map;
    }

    private static DataModel.Configuration.MonsterDefinition CreateMonster(int level)
    {
        var monster = new Persistence.BasicModel.MonsterDefinition
        {
            Id = Guid.NewGuid(),
            ObjectKind = NpcObjectKind.Monster,
            Designation = $"BenchMob_{level}",
        };
        monster.Attributes.Add(new Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.Level, Value = level });
        monster.Attributes.Add(new Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.MinimumPhysBaseDmg, Value = level * 2f });
        monster.Attributes.Add(new Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.MaximumPhysBaseDmg, Value = level * 2.5f });
        monster.Attributes.Add(new Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.DefenseBase, Value = level });
        monster.Attributes.Add(new Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.MaximumHealth, Value = level * 20f });
        return monster;
    }
}
