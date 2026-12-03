// <copyright file="SoloTidesSeasonSixCoverageTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Text.Json;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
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
                Assert.That(budget.Stats.Health, Is.InRange(1, 5_200), $"HP bounds {map.Number}/{definition.Number}");
                Assert.That(budget.Stats.Health, Is.LessThanOrEqualTo(definition[Stats.MaximumHealth]));
                Assert.That(budget.Stats.MinimumAttack, Is.LessThanOrEqualTo(budget.Stats.MaximumAttack));
                Assert.That(budget.TryGetAttribute(Stats.Level, out _), Is.False, "Original loot tier must not be overwritten.");
                Assert.That(budget.Zen, Is.InRange(5, 70), $"Zen bounds {map.Number}/{definition.Number}");
            }
            else if (spawn.SpawnTrigger != SpawnTrigger.Automatic || spawn.MaximumHealthOverride.HasValue)
            {
                scripted++;
            }
            else
            {
                uncovered.Add($"{map.Number}/{map.Discriminator}/{definition.Number}");
            }
        }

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
            Assert.That(boss, Is.Positive);
            Assert.That(maxWorldHealth, Is.GreaterThan(500));
        });
    }

    /// <summary>Player armor still helps but a landed late-world or finale hit cannot deal raw legacy damage.</summary>
    [TestCase(false, false, 30)]
    [TestCase(true, false, 44)]
    [TestCase(false, true, 96)]
    public void IncomingHitBudgetKeepsMissesAndCapsLandedBlows(bool elite, bool boss, int cap)
    {
        Assert.That(SoloTidesWorldBudget.CompactIncomingHit(0, 2500, elite, boss), Is.Zero);
        var minimum = SoloTidesWorldBudget.CompactIncomingHit(1, 2500, elite, boss);
        var middle = SoloTidesWorldBudget.CompactIncomingHit(20, 2500, elite, boss);
        Assert.That(minimum, Is.GreaterThan(0).And.LessThan(cap));
        Assert.That(middle, Is.InRange(minimum, cap));
        Assert.That(SoloTidesWorldBudget.CompactIncomingHit(int.MaxValue, 2500, elite, boss), Is.EqualTo(cap));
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
