// <copyright file="BotWarpCandidateTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.Resets;
using NUnit.Framework;

/// <summary>
/// Tests for the check which keeps a bot from warping to a map it cannot stand in,
/// warp candidate caching, cooldown short-circuiting, and no-candidate scan backoff.
/// </summary>
[TestFixture]
public class BotWarpCandidateTest
{
    /// <summary>
    /// A spawn gate without a single walkable tile strands whoever is placed there, so the map is
    /// not offered to a bot.
    /// </summary>
    [Test]
    public void MapWithBlockedSpawnGateIsRejected()
    {
        var map = CreateMap(gateIsWalkable: false);

        Assert.That(BotNavigator.HasWalkableSpawnGateCore(map), Is.False);
    }

    /// <summary>
    /// A spawn gate with walkable tiles is fine.
    /// </summary>
    [Test]
    public void MapWithWalkableSpawnGateIsAccepted()
    {
        var map = CreateMap(gateIsWalkable: true);

        Assert.That(BotNavigator.HasWalkableSpawnGateCore(map), Is.True);
    }

    /// <summary>
    /// A bot which lands on a blocked tile is not recovered to the destination's own spawn gate but
    /// to the one of its <see cref="GameMapDefinition.SafezoneMap"/> - which for dungeons and event
    /// maps (Icarus, Karutan 2, the Chaos Castles, ...) is a different map. So the destination's own
    /// gate being blocked does not make the map unusable.
    /// </summary>
    [Test]
    public void MapIsJudgedByItsSafezoneMapNotByItself()
    {
        var destination = CreateMap(gateIsWalkable: false);
        destination.SafezoneMap = CreateMap(gateIsWalkable: true);

        Assert.That(BotNavigator.HasWalkableSpawnGate(destination), Is.True);
    }

    /// <summary>
    /// The other half of the same rule: a destination with a perfectly good gate of its own is still
    /// rejected when the map it would be recovered to is the broken one.
    /// </summary>
    [Test]
    public void MapWithBrokenSafezoneMapIsRejected()
    {
        var destination = CreateMap(gateIsWalkable: true);
        destination.SafezoneMap = CreateMap(gateIsWalkable: false);

        Assert.That(BotNavigator.HasWalkableSpawnGate(destination), Is.False);
    }

    /// <summary>
    /// During <see cref="BotNavigator"/>'s warp cooldown, <see cref="BotNavigator.TryWarpToBetterMapAsync(DateTime)"/>
    /// short-circuits immediately before scanning maps or recording backoff state, even when a better map exists.
    /// </summary>
    [Test]
    public async ValueTask TryWarpToBetterMapShortCircuitsDuringCooldownAsync()
    {
        var (player, navigator, homeMap, midMap) = await CreateWarpTestFixtureAsync(plainLevel: 60).ConfigureAwait(false);
        var now = new DateTime(2026, 6, 1, 12, 0, 0, DateTimeKind.Utc);
        navigator.LastWarpUtc = now - TimeSpan.FromMinutes(1);
        player.LastAttackUtc = now - TimeSpan.FromMinutes(10); // barren too

        var warped = await navigator.TryWarpToBetterMapAsync(now).ConfigureAwait(false);

        Assert.That(warped, Is.False);
        Assert.That(player.CurrentMap?.Definition.Number, Is.EqualTo(homeMap.Number));
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(DateTime.MinValue));
        Assert.That(midMap.Number, Is.Not.EqualTo(homeMap.Number));
    }

    /// <summary>
    /// <see cref="BotNavigator.WarpCandidateTable"/> deduplicates permanent monsters descending by level,
    /// ignores non-automatic event spawns, pre-filters warpable maps with permanent spawns, and preserves
    /// both normal and mastered bot map selection (including master-floor fallback).
    /// </summary>
    [Test]
    public async ValueTask WarpCandidateTableMatchesNormalAndMasteredMapSelectionAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var config = gameContext.Configuration;
        config.MaximumLevel = 400;
        config.MinimumMonsterLevelForMasterExperience = 95;

        var homeMap = CreateMap(gateIsWalkable: true, mapNumber: 0);
        var lowMonster = CreateMonster(level: 20, damage: 10, defense: 5, health: 50);
        var eventMonster = CreateMonster(level: 99, damage: 10, defense: 5, health: 50);
        AddSpawn(homeMap, lowMonster, SpawnTrigger.Automatic);
        AddSpawn(homeMap, lowMonster, SpawnTrigger.Automatic); // duplicate monster definition
        AddSpawn(homeMap, eventMonster, SpawnTrigger.OnceAtEventStart); // non-permanent event spawn

        var midMap = CreateMap(gateIsWalkable: true, mapNumber: 1);
        var midMonsterA = CreateMonster(level: 50, damage: 20, defense: 10, health: 100);
        var midMonsterB = CreateMonster(level: 70, damage: 25, defense: 12, health: 120);
        AddSpawn(midMap, midMonsterA, SpawnTrigger.Automatic);
        AddSpawn(midMap, midMonsterB, SpawnTrigger.Automatic);

        var masterMap = CreateMap(gateIsWalkable: true, mapNumber: 2);
        var masterMonster = CreateMonster(level: 100, damage: 30, defense: 15, health: 150);
        AddSpawn(masterMap, masterMonster, SpawnTrigger.Automatic);

        var unwarpableMap = CreateMap(gateIsWalkable: true, mapNumber: 3);
        AddSpawn(unwarpableMap, CreateMonster(level: 110, damage: 10, defense: 5, health: 50), SpawnTrigger.Automatic);

        var emptyMap = CreateMap(gateIsWalkable: true, mapNumber: 4);

        config.Maps.Clear();
        config.Maps.Add(homeMap);
        config.Maps.Add(midMap);
        config.Maps.Add(masterMap);
        config.Maps.Add(unwarpableMap);
        config.Maps.Add(emptyMap);

        config.WarpList.Clear();
        AddWarp(config, homeMap, levelRequirement: 10, costs: 100);
        AddWarp(config, midMap, levelRequirement: 40, costs: 100);
        AddWarp(config, masterMap, levelRequirement: 100, costs: 100);
        AddWarp(config, emptyMap, levelRequirement: 10, costs: 100);

        var table = BotNavigator.GetWarpCandidateTable(config);
        Assert.That(table.WarpableMaps.Select(m => m.Map.Number), Is.EquivalentTo(new short[] { 0, 1, 2 }));
        Assert.That(table.TryGetMapMonsters(homeMap, out var homeMonsters), Is.True);
        Assert.That(homeMonsters!.Select(m => m.Level), Is.EqualTo(new[] { 20 }));
        Assert.That(table.TryGetMapMonsters(midMap, out var midMonsters), Is.True);
        Assert.That(midMonsters!.Select(m => m.Level), Is.EqualTo(new[] { 70, 50 }));

        var player = await CreateConfiguredBotAsync(gameContext, homeMap, plainLevel: 80, defensePvm: 500, attackPower: 500).ConfigureAwait(false);
        var navigator = new BotNavigator(player);

        // Normal bot picks midMap (level 70 safe monsters; cannot legally warp to masterMap requiring level 100).
        Assert.That(navigator.TryPickBetterMap(escape: false, out _, out var pickedNormal, out var normalLevel), Is.True);
        Assert.That(pickedNormal.Number, Is.EqualTo(midMap.Number));
        Assert.That(normalLevel, Is.EqualTo(70));

        // Mastered bot at max level prefers masterMap (>= MinimumMonsterLevelForMasterExperience = 95).
        player.SelectedCharacter!.CharacterClass!.IsMasterClass = true;
        player.Attributes![Stats.Level] = 400;
        Assert.That(navigator.TryPickBetterMap(escape: false, out _, out var pickedMaster, out var masterLevel), Is.True);
        Assert.That(pickedMaster.Number, Is.EqualTo(masterMap.Number));
        Assert.That(masterLevel, Is.EqualTo(100));

        // When masterMap is not safe (monster hits too hard), mastered bot falls back to midMap by safety alone.
        var deadlyMasterMap = CreateMap(gateIsWalkable: true, mapNumber: 5);
        AddSpawn(deadlyMasterMap, CreateMonster(level: 105, damage: 100_000, defense: 10, health: 100), SpawnTrigger.Automatic);
        var fallbackConfig = GameContextTestHelper.CreateGameContext();
        fallbackConfig.Configuration.MaximumLevel = 400;
        fallbackConfig.Configuration.MinimumMonsterLevelForMasterExperience = 95;
        fallbackConfig.Configuration.Maps.Clear();
        fallbackConfig.Configuration.Maps.Add(homeMap);
        fallbackConfig.Configuration.Maps.Add(midMap);
        fallbackConfig.Configuration.Maps.Add(deadlyMasterMap);
        fallbackConfig.Configuration.WarpList.Clear();
        AddWarp(fallbackConfig.Configuration, homeMap, levelRequirement: 10, costs: 100);
        AddWarp(fallbackConfig.Configuration, midMap, levelRequirement: 40, costs: 100);
        AddWarp(fallbackConfig.Configuration, deadlyMasterMap, levelRequirement: 100, costs: 100);

        var fallbackBot = await CreateConfiguredBotAsync(fallbackConfig, homeMap, plainLevel: 400, defensePvm: 500, attackPower: 500).ConfigureAwait(false);
        fallbackBot.SelectedCharacter!.CharacterClass!.IsMasterClass = true;
        var fallbackNav = new BotNavigator(fallbackBot);

        Assert.That(fallbackNav.TryPickBetterMap(escape: false, out _, out var fallbackPicked, out var fallbackLevel), Is.True);
        Assert.That(fallbackPicked.Number, Is.EqualTo(midMap.Number));
        Assert.That(fallbackLevel, Is.EqualTo(70));
    }

    /// <summary>
    /// A synthetic map not registered in <see cref="GameConfiguration.Maps"/> falls back to scanning its
    /// own <see cref="GameMapDefinition.MonsterSpawns"/> without throwing a lookup error.
    /// </summary>
    [Test]
    public async ValueTask BestSafeLevelFallsBackForSyntheticMapOutsideConfigurationAsync()
    {
        var (player, navigator, _, _) = await CreateWarpTestFixtureAsync(plainLevel: 50).ConfigureAwait(false);
        var syntheticMap = CreateMap(gateIsWalkable: true, mapNumber: 99);
        AddSpawn(syntheticMap, CreateMonster(level: 25, damage: 10, defense: 5, health: 50), SpawnTrigger.Automatic);

        Assert.That(navigator.BestSafeLevel(syntheticMap), Is.EqualTo(25));
        Assert.That(player.GameContext.Configuration.Maps.Contains(syntheticMap), Is.False);
    }

    /// <summary>
    /// When no better map is available, <see cref="BotNavigator.TryWarpToBetterMapAsync(DateTime)"/> sets
    /// per-bot backoff and suppresses duplicate same-tick and within-window scans until backoff expires.
    /// </summary>
    [Test]
    public async ValueTask NoCandidateScanSetsBackoffAndSuppressesDuplicateCallsAsync()
    {
        var (player, navigator, _, midMap) = await CreateWarpTestFixtureAsync(plainLevel: 60).ConfigureAwait(false);
        await player.WarpToAsync(midMap.ExitGates.First()).ConfigureAwait(false);
        var t0 = new DateTime(2026, 6, 1, 12, 0, 0, DateTimeKind.Utc);
        player.LastAttackUtc = t0;
        navigator.LastWarpUtc = DateTime.MinValue;

        Assert.That(await navigator.TryWarpToBetterMapAsync(t0).ConfigureAwait(false), Is.False);
        var expectedNext = t0 + BotNavigator.WarpNoCandidateBackoff;
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(expectedNext));

        // Duplicate same-tick call and mid-backoff call do not advance NextWarpScanUtc.
        Assert.That(await navigator.TryWarpToBetterMapAsync(t0).ConfigureAwait(false), Is.False);
        Assert.That(await navigator.TryWarpToBetterMapAsync(t0 + TimeSpan.FromSeconds(5)).ConfigureAwait(false), Is.False);
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(expectedNext));

        // Once backoff expires, a fresh scan runs and schedules the next window.
        var t1 = expectedNext;
        Assert.That(await navigator.TryWarpToBetterMapAsync(t1).ConfigureAwait(false), Is.False);
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(t1 + BotNavigator.WarpNoCandidateBackoff));
    }

    /// <summary>
    /// Gaining a plain level immediately bypasses no-candidate backoff so the bot warps to newly unlocked maps.
    /// </summary>
    [Test]
    public async ValueTask BackoffIsBypassedOnLevelUpAsync()
    {
        // midMap warp requires level 50; bot starts at 49 on homeMap.
        var (player, navigator, _, midMap) = await CreateWarpTestFixtureAsync(plainLevel: 49, midWarpLevel: 50).ConfigureAwait(false);
        var t0 = new DateTime(2026, 6, 1, 12, 0, 0, DateTimeKind.Utc);
        player.LastAttackUtc = t0;

        Assert.That(await navigator.TryWarpToBetterMapAsync(t0).ConfigureAwait(false), Is.False);
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(t0 + BotNavigator.WarpNoCandidateBackoff));

        // Level up to 50 within backoff window -> bypasses backoff and warps to midMap.
        player.Attributes![Stats.Level] = 50;
        Assert.That(await navigator.TryWarpToBetterMapAsync(t0 + TimeSpan.FromSeconds(1)).ConfigureAwait(false), Is.True);
        Assert.That(player.CurrentMap?.Definition.Number, Is.EqualTo(midMap.Number));
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(DateTime.MinValue));
    }

    /// <summary>
    /// Losing defense (such as a buff expiring) so the current map becomes hostile immediately bypasses backoff
    /// and escapes to a safe map.
    /// </summary>
    [Test]
    public async ValueTask BackoffIsBypassedOnDefenseDropMakingMapHostileAsync()
    {
        var (player, navigator, homeMap, midMap) = await CreateWarpTestFixtureAsync(plainLevel: 60, midMonsterDamage: 300).ConfigureAwait(false);
        await player.WarpToAsync(midMap.ExitGates.First()).ConfigureAwait(false);
        var t0 = new DateTime(2026, 6, 1, 12, 0, 0, DateTimeKind.Utc);
        player.LastAttackUtc = t0;
        navigator.LastWarpUtc = DateTime.MinValue;

        // Safe on midMap initially (defensePvm = 500 > 300), no better map -> enters backoff.
        Assert.That(await navigator.TryWarpToBetterMapAsync(t0).ConfigureAwait(false), Is.False);
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(t0 + BotNavigator.WarpNoCandidateBackoff));

        // Defense buff expires -> midMap becomes hostile -> bypasses backoff and escapes to homeMap.
        var defenseBuff = new SimpleElement(-500f, AggregateType.AddRaw);
        player.Attributes!.AddElement(defenseBuff, Stats.DefensePvm);
        Assert.That(await navigator.TryWarpToBetterMapAsync(t0 + TimeSpan.FromSeconds(1)).ConfigureAwait(false), Is.True);
        Assert.That(player.CurrentMap?.Definition.Number, Is.EqualTo(homeMap.Number));
    }

    /// <summary>
    /// Transitioning into a barren state immediately bypasses backoff and steps down to an easier map.
    /// </summary>
    [Test]
    public async ValueTask BackoffIsBypassedOnBarrenTransitionAsync()
    {
        var (player, navigator, homeMap, midMap) = await CreateWarpTestFixtureAsync(plainLevel: 60).ConfigureAwait(false);
        await player.WarpToAsync(midMap.ExitGates.First()).ConfigureAwait(false);
        var t0 = new DateTime(2026, 6, 1, 12, 0, 0, DateTimeKind.Utc);
        player.LastAttackUtc = t0;
        navigator.LastWarpUtc = DateTime.MinValue;

        Assert.That(await navigator.TryWarpToBetterMapAsync(t0).ConfigureAwait(false), Is.False);
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(t0 + BotNavigator.WarpNoCandidateBackoff));

        // Transition to barren (no hit for > 3 minutes) within backoff -> steps down to homeMap.
        player.LastAttackUtc = t0 - TimeSpan.FromMinutes(4);
        Assert.That(await navigator.TryWarpToBetterMapAsync(t0 + TimeSpan.FromSeconds(1)).ConfigureAwait(false), Is.True);
        Assert.That(player.CurrentMap?.Definition.Number, Is.EqualTo(homeMap.Number));
    }

    /// <summary>
    /// Changing map or performing a character reset bypasses/clears backoff so the bot re-evaluates immediately.
    /// </summary>
    [Test]
    public async ValueTask BackoffIsBypassedOnMapChangeAndClearedOnResetAsync()
    {
        var (player, navigator, homeMap, midMap) = await CreateWarpTestFixtureAsync(plainLevel: 60).ConfigureAwait(false);
        await player.WarpToAsync(midMap.ExitGates.First()).ConfigureAwait(false);
        var t0 = new DateTime(2026, 6, 1, 12, 0, 0, DateTimeKind.Utc);
        player.LastAttackUtc = t0;
        navigator.LastWarpUtc = DateTime.MinValue;

        Assert.That(await navigator.TryWarpToBetterMapAsync(t0).ConfigureAwait(false), Is.False);
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(t0 + BotNavigator.WarpNoCandidateBackoff));

        // Map change to homeMap within backoff -> bypasses backoff and warps back to midMap.
        await player.WarpToAsync(homeMap.ExitGates.First()).ConfigureAwait(false);
        Assert.That(await navigator.TryWarpToBetterMapAsync(t0 + TimeSpan.FromSeconds(1)).ConfigureAwait(false), Is.True);
        Assert.That(player.CurrentMap?.Definition.Number, Is.EqualTo(midMap.Number));

        // Character reset clears backoff.
        navigator.NextWarpScanUtc = DateTime.UtcNow + TimeSpan.FromMinutes(5);
        var resetConfig = new ResetConfiguration { RequiredLevel = 50, ResetLimit = 10 };
        player.GameContext.PlugInManager.ActivatePlugIn<ResetFeaturePlugIn>();
        var resetPlugIn = player.GameContext.FeaturePlugIns.GetPlugIn<ResetFeaturePlugIn>();
        if (resetPlugIn is not null)
        {
            resetPlugIn.Configuration = resetConfig;
        }
        else
        {
            player.GameContext.FeaturePlugIns.AddPlugIn(new ResetFeaturePlugIn { Configuration = resetConfig }, true);
        }

        Assert.That(await navigator.TryResetCharacterAsync().ConfigureAwait(false), Is.False); // rolls grace delay
        var resetDueField = typeof(BotNavigator).GetField(
            "_resetDueAtUtc",
            System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!;
        resetDueField.SetValue(navigator, DateTime.UtcNow - TimeSpan.FromSeconds(1));
        Assert.That(await navigator.TryResetCharacterAsync().ConfigureAwait(false), Is.True);
        Assert.That(navigator.NextWarpScanUtc, Is.EqualTo(DateTime.MinValue));
    }

    /// <summary>
    /// A successful warp records the supplied <c>utcNow</c> timestamp for both warp cooldown and the
    /// barren-map timer rather than overwriting them with wall-clock time.
    /// </summary>
    [Test]
    public async ValueTask SuccessfulWarpRecordsProvidedUtcTimestampForCooldownAndBarrenTimerAsync()
    {
        var (player, navigator, _, midMap) = await CreateWarpTestFixtureAsync(plainLevel: 60).ConfigureAwait(false);
        var t0 = new DateTime(2026, 6, 1, 12, 0, 0, DateTimeKind.Utc);
        player.LastAttackUtc = t0 - TimeSpan.FromMinutes(1);

        Assert.That(await navigator.TryWarpToBetterMapAsync(t0).ConfigureAwait(false), Is.True);
        Assert.That(player.CurrentMap?.Definition.Number, Is.EqualTo(midMap.Number));
        Assert.That(navigator.LastWarpUtc, Is.EqualTo(t0));
        Assert.That(player.LastAttackUtc, Is.EqualTo(t0));
    }

    private static async ValueTask<(OfflinePlayer Player, BotNavigator Navigator, GameMapDefinition HomeMap, GameMapDefinition MidMap)>
        CreateWarpTestFixtureAsync(int plainLevel, int midWarpLevel = 40, float midMonsterDamage = 20f)
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var config = gameContext.Configuration;

        var homeMap = CreateMap(gateIsWalkable: true, mapNumber: 0);
        AddSpawn(homeMap, CreateMonster(level: 15, damage: 5, defense: 2, health: 40), SpawnTrigger.Automatic);

        var midMap = CreateMap(gateIsWalkable: true, mapNumber: 1);
        AddSpawn(midMap, CreateMonster(level: 50, damage: midMonsterDamage, defense: 10, health: 100), SpawnTrigger.Automatic);

        config.Maps.Clear();
        config.Maps.Add(homeMap);
        config.Maps.Add(midMap);
        config.WarpList.Clear();
        AddWarp(config, homeMap, levelRequirement: 1, costs: 100);
        AddWarp(config, midMap, levelRequirement: midWarpLevel, costs: 100);

        var player = await CreateConfiguredBotAsync(gameContext, homeMap, plainLevel, defensePvm: 500, attackPower: 500).ConfigureAwait(false);
        var navigator = new BotNavigator(player);
        return (player, navigator, homeMap, midMap);
    }

    private static async ValueTask<OfflinePlayer> CreateConfiguredBotAsync(
        IGameContext gameContext,
        GameMapDefinition startMap,
        int plainLevel,
        float defensePvm,
        float attackPower)
    {
        var player = await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(gameContext).ConfigureAwait(false);
        player.SelectedCharacter!.CharacterClass!.HomeMap = startMap;
        await player.WarpToAsync(startMap.ExitGates.First()).ConfigureAwait(false);
        player.Attributes![Stats.Level] = plainLevel;
        player.Attributes.AddElement(new SimpleElement(defensePvm, AggregateType.AddRaw), Stats.DefensePvm);
        player.Attributes.AddElement(new SimpleElement(1000f, AggregateType.AddRaw), Stats.MaximumHealth);
        player.Attributes.AddElement(new SimpleElement(attackPower, AggregateType.AddRaw), Stats.MaximumPhysBaseDmg);
        player.Attributes.AddElement(new SimpleElement(attackPower, AggregateType.AddRaw), Stats.MinimumPhysBaseDmg);
        player.Money = 100_000;
        return player;
    }

    private static MonsterDefinition CreateMonster(int level, float damage, float defense, float health)
    {
        var monster = new MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition
        {
            Id = Guid.NewGuid(),
            ObjectKind = NpcObjectKind.Monster,
            Designation = $"TestMob_{level}",
        };
        monster.Attributes.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.Level, Value = level });
        monster.Attributes.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.MinimumPhysBaseDmg, Value = damage });
        monster.Attributes.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.MaximumPhysBaseDmg, Value = damage });
        monster.Attributes.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.DefenseBase, Value = defense });
        monster.Attributes.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute { AttributeDefinition = Stats.MaximumHealth, Value = health });
        return monster;
    }

    private static void AddSpawn(GameMapDefinition map, MonsterDefinition monster, SpawnTrigger trigger)
    {
        map.MonsterSpawns.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterSpawnArea
        {
            Id = Guid.NewGuid(),
            GameMap = map,
            MonsterDefinition = monster,
            Quantity = 5,
            SpawnTrigger = trigger,
        });
    }

    private static void AddWarp(GameConfiguration config, GameMapDefinition map, int levelRequirement, int costs)
    {
        config.WarpList.Add(new MUnique.OpenMU.Persistence.BasicModel.WarpInfo
        {
            Id = Guid.NewGuid(),
            Name = $"Warp_{map.Number}",
            LevelRequirement = levelRequirement,
            Costs = costs,
            Gate = map.ExitGates.First(),
        });
    }

    /// <summary>
    /// Creates a map with a single spawn gate, on terrain which is either walkable there or not.
    /// </summary>
    /// <param name="gateIsWalkable">Whether the tiles of the spawn gate are walkable.</param>
    /// <param name="mapNumber">The map number.</param>
    /// <returns>The map definition.</returns>
    private static GameMapDefinition CreateMap(bool gateIsWalkable, short mapNumber = 0)
    {
        const byte gateX1 = 10;
        const byte gateY1 = 10;
        const byte gateX2 = 13;
        const byte gateY2 = 13;

        // Each map gets its own id, so the process-wide cache of HasWalkableSpawnGate can't carry a
        // verdict over from another test.
        var map = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition
        {
            Id = Guid.NewGuid(),
            Number = mapNumber,
            Name = $"TestMap_{mapNumber}",
            TerrainData = new byte[ushort.MaxValue + 3],
        };

        if (!gateIsWalkable)
        {
            for (int x = gateX1; x <= gateX2; x++)
            {
                for (int y = gateY1; y <= gateY2; y++)
                {
                    // Only the values 0 (walkable) and 1 (safezone) are walkable - see GameMapTerrain.
                    map.TerrainData[3 + (y * 256) + x] = 4;
                }
            }
        }

        map.ExitGates.Add(new MUnique.OpenMU.Persistence.BasicModel.ExitGate
        {
            Id = Guid.NewGuid(),
            Map = map,
            X1 = gateX1,
            Y1 = gateY1,
            X2 = gateX2,
            Y2 = gateY2,
            IsSpawnGate = true,
        });

        return map;
    }
}
