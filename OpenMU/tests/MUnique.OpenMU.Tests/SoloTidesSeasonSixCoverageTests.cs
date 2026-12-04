// <copyright file="SoloTidesSeasonSixCoverageTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Text.Json;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.PlugIns;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.Updates;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;

/// <summary>Inventories loaded Season 6 definitions and measures which are governed by the campaign.</summary>
[TestFixture]
public class SoloTidesSeasonSixCoverageTests
{
    /// <summary>Inventory the actual content graph; report scripted and uncovered paths, not just the edited rows.</summary>
    [Test]
    public async Task InventoryLiveSeasonSixNumericalAuthorityAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false).ConfigureAwait(false);
        using var read = provider.CreateNewConfigurationContext();
        var configuration = (await read.GetAsync<GameConfiguration>().ConfigureAwait(false)).Single();
        using var write = provider.CreateNewContext(configuration);
        new SoloBalanceInitializer(write, configuration).Initialize();
        // Include the explicit legacy replay for older databases; the real Startup smoke separately
        // verifies that fresh in-memory data installs this profile after the mandatory update phase.
        await new SoloCombatBalanceSeason6UpdatePlugIn().ApplyUpdateAsync(write, configuration).ConfigureAwait(false);
        Assert.That(SoloTidesInitializer.TryInstall(write, configuration), Is.True);

        // ChaosCastleContext explicitly instantiates the authored ManuallyForEvent roster.
        var chaosCastleMaps = configuration.MiniGameDefinitions.Where(g => g.Type == MiniGameType.ChaosCastle)
            .Select(g => g.Entrance?.Map?.Number).OfType<short>().ToHashSet();
        var combatBindings = configuration.Maps.SelectMany(map => map.MonsterSpawns.Select(spawn => (map, spawn)))
            .Where(v => v.spawn.Quantity > 0 && v.spawn.MonsterDefinition?.ObjectKind == NpcObjectKind.Monster)
            .ToArray();
        var qu = configuration.Monsters.SelectMany(m => m.Quests).Distinct().ToArray();
        var crafting = configuration.Monsters.SelectMany(m => m.ItemCraftings).Distinct().ToArray();
        var opening = 0;
        var finale = 0;
        var world = 0;
        var elite = 0;
        var boss = 0;
        var maxWorldHealth = 0;
        var scripted = 0;
        var adaptedScripted = 0;
        var scriptedHeavy = 0;
        var scriptedExplicit = 0;
        var scriptedSpecial = new Dictionary<string, int>();
        var uncovered = new List<string>();
        foreach (var (map, spawn) in combatBindings)
        {
            var definition = spawn.MonsterDefinition!;
            if (SoloTidesStarterBudget.Find(map, spawn, definition) is not null)
            {
                opening++;
            }
            else if (SoloTidesFinaleBudget.Find(map, spawn, definition) is not null)
            {
                finale++;
            }
            else if (SoloTidesWorldBudget.Find(map, spawn, definition) is { } budget)
            {
                world++;
                elite += budget.Elite ? 1 : 0;
                boss += budget.Boss ? 1 : 0;
                maxWorldHealth = Math.Max(maxWorldHealth, budget.Stats.Health);
                Assert.That(budget.Stats.Health, Is.InRange(1, 245000), $"HP bounds {map.Number}/{definition.Number}");
                Assert.That(budget.Stats.MinimumAttack, Is.LessThanOrEqualTo(budget.Stats.MaximumAttack));
                Assert.That(budget.TryGetAttribute(Stats.Level, out _), Is.False, "Original loot tier must not be overwritten.");
                Assert.That(budget.Zen, Is.InRange(5, 70), $"Zen bounds {map.Number}/{definition.Number}");
            }
            else if (SoloTidesEventBudget.Find(spawn, definition, manuallyCreatedByEvent: chaosCastleMaps.Contains(map.Number)) is { } eventBudget)
            {
                adaptedScripted++;
                scriptedHeavy += eventBudget.Heavy ? 1 : 0;
                Assert.That(eventBudget.Stats.Health, Is.InRange(1, 4500));
                Assert.That(eventBudget.Stats.Health, Is.LessThanOrEqualTo(definition[Stats.MaximumHealth]));
                Assert.That(eventBudget.TryGetAttribute(Stats.Level, out _), Is.False);
            }
            else if (spawn.SpawnTrigger != SpawnTrigger.Automatic || spawn.MaximumHealthOverride.HasValue)
            {
                scripted++;
                scriptedExplicit += spawn.MaximumHealthOverride.HasValue ? 1 : 0;
                var reason = $"{spawn.SpawnTrigger}:{spawn.MaximumHealthOverride.HasValue}";
                scriptedSpecial[reason] = scriptedSpecial.GetValueOrDefault(reason) + 1;
            }
            else
            {
                uncovered.Add($"{map.Number}/{map.Discriminator}/{definition.Number}");
            }
        }

        var plugins = new PlugInManager([], NullLoggerFactory.Instance, null, null);
        var mapFactory = new MapInitializer(configuration, NullLogger<MapInitializer>.Instance, NullDropGenerator.Instance, null);
        await using var context = new GameContext(configuration, provider, mapFactory,
            NullLoggerFactory.Instance, plugins, NullDropGenerator.Instance, new ConfigurationChangeMediator());
        // A stock fixed coordinate can be blocked on a variant map. Measure the real
        // budget on an authored fixed point a monster can actually stand on.
        var (eventMap, representativeSpawn) = combatBindings.Where(pair =>
                pair.spawn.X1 == pair.spawn.X2 && pair.spawn.Y1 == pair.spawn.Y2
                && SoloTidesEventBudget.Find(pair.spawn, pair.spawn.MonsterDefinition!) is not null)
            .GroupBy(pair => pair.map)
            .SelectMany(group =>
            {
                var map = mapFactory.CreateGameMap(group.Key);
                return group.Select(pair => (Map: map, Spawn: pair.spawn));
            })
            .First(pair => pair.Map.Terrain.WalkMap[pair.Spawn.X1, pair.Spawn.Y1]
                           && !pair.Map.Terrain.SafezoneMap[pair.Spawn.X1, pair.Spawn.Y1]);
        var eventState = new Mock<IEventStateProvider>();
        eventState.Setup(s => s.IsEventRunning).Returns(true);
        await using var eventNpc = new Monster(representativeSpawn, representativeSpawn.MonsterDefinition!, eventMap, NullDropGenerator.Instance,
            new Mock<INpcIntelligence>().Object, plugins, context.PathFinderPool, eventState.Object, configuration);
        eventNpc.Initialize();
        Assert.That(eventNpc.EventBudget, Is.Not.Null);
        Assert.That(eventNpc.Health, Is.EqualTo(eventNpc.EventBudget!.Value.Stats.Health));
        Assert.That(eventNpc.WorldBudget, Is.Null);
        Assert.That(eventNpc.CampaignZen, Is.Zero);

        var explicitOverride = new MUnique.OpenMU.Persistence.BasicModel.MonsterSpawnArea
        {
            MonsterDefinition = representativeSpawn.MonsterDefinition,
            Quantity = representativeSpawn.Quantity,
            SpawnTrigger = representativeSpawn.SpawnTrigger,
            MaximumHealthOverride = 12345,
        };
        Assert.That(SoloTidesEventBudget.Find(explicitOverride, representativeSpawn.MonsterDefinition!, true), Is.Null);
        explicitOverride.MaximumHealthOverride = null;
        explicitOverride.SpawnTrigger = SpawnTrigger.ManuallyForEvent;
        Assert.That(SoloTidesEventBudget.Find(explicitOverride, representativeSpawn.MonsterDefinition!), Is.Null);
        Assert.That(SoloTidesEventBudget.Find(explicitOverride, representativeSpawn.MonsterDefinition!, true), Is.Not.Null);

        var report = new
        {
            classes = configuration.CharacterClasses.Count,
            selectableClasses = configuration.CharacterClasses.Count(c => c.CanGetCreated),
            skills = configuration.Skills.Count,
            masterSkills = configuration.Skills.Count(s => s.MasterDefinition is not null),
            items = configuration.Items.Count,
            itemOptions = configuration.ItemOptions.Count,
            baseEquipmentEffects = configuration.Items.Sum(i => i.BasePowerUpAttributes.Count),
            effects = configuration.MagicEffects.Count,
            itemLevelTables = configuration.ItemLevelBonusTables.Count,
            itemSets = configuration.ItemSetGroups.Count,
            jewelMixes = configuration.JewelMixes.Count,
            maps = configuration.Maps.Count,
            monstersAndNpc = configuration.Monsters.Count,
            ordinaryMonsterDefinitions = configuration.Monsters.Count(m => m.ObjectKind == NpcObjectKind.Monster),
            vendors = configuration.Monsters.Count(m => m.MerchantStore is not null),
            spawnBindings = combatBindings.Length,
            opening,
            finale,
            world,
            elite,
            boss,
            maxWorldHealth,
            scripted,
            adaptedScripted,
            scriptedHeavy,
            scriptedExplicit,
            scriptedSpecial,
            uncovered,
            activeEvents = configuration.MiniGameDefinitions.Count,
            quests = qu.Length,
            craftings = crafting.Length,
            warps = configuration.WarpList.Count,
            dropGroups = configuration.DropItemGroups.Count,
        };
        TestContext.Progress.WriteLine("SOLO_TIDES_INVENTORY " + JsonSerializer.Serialize(report));
        Assert.Multiple(() =>
        {
            Assert.That(report.selectableClasses, Is.EqualTo(7));
            Assert.That(report.classes, Is.EqualTo(18));
            Assert.That(opening, Is.GreaterThanOrEqualTo(24));
            Assert.That(finale, Is.EqualTo(11));
            Assert.That(world, Is.GreaterThan(100));
            Assert.That(adaptedScripted, Is.GreaterThan(100));
            Assert.That(boss, Is.Positive);
            Assert.That(maxWorldHealth, Is.GreaterThan(20000));
        });
    }

    /// <summary>Player armor still helps but a landed late-world or finale hit cannot deal raw legacy damage.</summary>
    [TestCase(false, false, 700)]
    [TestCase(true, false, 875)]
    [TestCase(false, true, 1200)]
    public void IncomingHitBudgetKeepsMissesAndCapsLandedBlows(bool elite, bool boss, int cap)
    {
        Assert.That(SoloTidesWorldBudget.CompactIncomingHit(0, 2500, elite, boss), Is.Zero);
        var minimum = SoloTidesWorldBudget.CompactIncomingHit(1, 2500, elite, boss);
        var middle = SoloTidesWorldBudget.CompactIncomingHit(20, 2500, elite, boss);
        Assert.That(minimum, Is.GreaterThan(0).And.LessThan(cap));
        Assert.That(middle, Is.InRange(minimum, cap));
        Assert.That(SoloTidesWorldBudget.CompactIncomingHit(int.MaxValue, 2500, elite, boss), Is.EqualTo(cap));
    }

    /// <summary>Enabled player combat preserves misses and gear benefit without raw burst inflation.</summary>
    [TestCase(100, 0, 16)]
    [TestCase(800, 400, 87)]
    [TestCase(5000, 2000, 155)]
    public void SoloPvpUsesHealthAndShieldBudget(int health, int shield, int ceiling)
    {
        Assert.That(SoloTidesWorldBudget.CompactPlayerVersusPlayerHit(0, health, shield), Is.Zero);
        Assert.That(SoloTidesWorldBudget.CompactPlayerVersusPlayerHit(5, health, shield), Is.InRange(1, 5));
        Assert.That(SoloTidesWorldBudget.CompactPlayerVersusPlayerHit(int.MaxValue, health, shield), Is.EqualTo(ceiling));
    }

    /// <summary>A valid upgrade and a critical hit remain visible at each chapter.</summary>
    [TestCase(1, 20)]
    [TestCase(90, 100)]
    [TestCase(240, 350)]
    public void OrdinaryHitsKeepTheirMarginalEquipmentValue(int level, int raw)
    {
        var first = SoloTidesWorldBudget.CampaignHit(raw, level);
        var doubled = SoloTidesWorldBudget.CampaignHit(2 * raw, level);
        Assert.That(doubled, Is.EqualTo(first * 2).Within(1));
        Assert.That(SoloTidesWorldBudget.CampaignHit(0, level), Is.Zero);
        Assert.That(SoloTidesWorldBudget.CampaignHit(int.MaxValue, level), Is.EqualTo(65535));
        if (level == 240)
        {
            Assert.That(first, Is.GreaterThan(10000));
        }
    }

    /// <summary>High raw damage still helps and cannot pass the bounded direct hit scale.</summary>
    [Test]
    public void WorldDirectHitIsMonotoneAndBounded()
    {
        foreach (var limit in new[] { 22.0, 75.0, 165.0, 192.0 })
        {
            var previous = 0;
            for (var raw = 0; raw <= 100_000; raw += 3)
            {
                var effective = SoloTidesWorldBudget.CompactHit(raw, limit);
                Assert.That(effective, Is.InRange(previous, Math.Min(raw, limit)));
                previous = effective;
            }
        }
    }
}
