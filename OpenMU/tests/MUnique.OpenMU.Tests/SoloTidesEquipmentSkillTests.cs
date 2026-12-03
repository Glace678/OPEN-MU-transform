// <copyright file="SoloTidesEquipmentSkillTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Text.Json;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.Updates;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;

/// <summary>Checks the installed default Season 6 gear, skill resources, and exact NPC payment curves.</summary>
[TestFixture]
public class SoloTidesEquipmentSkillTests
{
    /// <summary>Actual configuration references must be compact, never raised, and stable on reinstallation.</summary>
    [Test]
    public async Task DefaultDataBudgetsAreAppliedExactlyOnceAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false).ConfigureAwait(false);
        using var read = provider.CreateNewConfigurationContext();
        var config = (await read.GetAsync<GameConfiguration>().ConfigureAwait(false)).Single();
        using var write = provider.CreateNewContext(config);
        Assert.That(SoloTidesInitializer.TryInstall(write, config), Is.False);
        new SoloBalanceInitializer(write, config).Initialize();
        await new SoloCombatBalanceSeason6UpdatePlugIn().ApplyUpdateAsync(write, config).ConfigureAwait(false);

        var classGrowth = Capture(config.CharacterClasses.SelectMany(c => c.AttributeCombinations), x => x.InputOperand);
        var itemBase = Capture(config.Items.SelectMany(i => i.BasePowerUpAttributes), x => x.BaseValue);
        var itemRequirements = Capture(config.Items.SelectMany(i => i.Requirements), x => x.MinimumValue);
        var itemTables = Capture(config.ItemLevelBonusTables.SelectMany(t => t.BonusPerLevel), x => x.AdditionalValue);
        var skillDamage = Capture(config.Skills, x => x.AttackDamage);
        var cooldown = Capture(config.Skills, x => x.CooldownSeconds);
        var mana = Capture(config.Skills.SelectMany(s => s.ConsumeRequirements).Where(r => r.Attribute == Stats.CurrentMana), x => x.MinimumValue);
        var ability = Capture(config.Skills.SelectMany(s => s.ConsumeRequirements).Where(r => r.Attribute == Stats.CurrentAbility), x => x.MinimumValue);
        var identities = config.Skills.Select(s => (s.Number, s.DamageType, s.SkillType, s.Range, s.NumberOfHitsPerAttack)).ToArray();

        Assert.That(SoloTidesInitializer.TryInstall(write, config), Is.True);
        var report = new
        {
            classGrowth = CountChanges(classGrowth),
            itemBase = CountChanges(itemBase),
            itemRequirements = CountChanges(itemRequirements),
            itemTables = CountChanges(itemTables),
            skillDamage = CountChanges(skillDamage),
            cooldown = CountChanges(cooldown),
            mana = CountChanges(mana),
            ability = CountChanges(ability),
        };
        Assert.Multiple(() =>
        {
            Assert.That(report.classGrowth, Is.GreaterThan(15));
            Assert.That(report.itemBase, Is.GreaterThan(50));
            Assert.That(report.itemRequirements, Is.GreaterThan(50));
            Assert.That(report.skillDamage, Is.GreaterThan(20));
            Assert.That(report.mana, Is.GreaterThan(20));
            Assert.That(report.ability, Is.Positive);
            Assert.That(config.Skills.Select(s => (s.Number, s.DamageType, s.SkillType, s.Range, s.NumberOfHitsPerAttack)), Is.EqualTo(identities));
        });
        TestContext.Progress.WriteLine("SOLO_TIDES_GEAR_AND_SKILL " + JsonSerializer.Serialize(report));

        var previous = (classGrowth.Select(x => x.Get()).ToArray(), itemBase.Select(x => x.Get()).ToArray(),
            itemRequirements.Select(x => x.Get()).ToArray(), skillDamage.Select(x => x.Get()).ToArray(),
            mana.Select(x => x.Get()).ToArray(), ability.Select(x => x.Get()).ToArray());
        Assert.That(SoloTidesInitializer.TryInstall(write, config), Is.False);
        Assert.Multiple(() =>
        {
            Assert.That(classGrowth.Select(x => x.Get()), Is.EqualTo(previous.Item1));
            Assert.That(itemBase.Select(x => x.Get()), Is.EqualTo(previous.Item2));
            Assert.That(itemRequirements.Select(x => x.Get()), Is.EqualTo(previous.Item3));
            Assert.That(skillDamage.Select(x => x.Get()), Is.EqualTo(previous.Item4));
            Assert.That(mana.Select(x => x.Get()), Is.EqualTo(previous.Item5));
            Assert.That(ability.Select(x => x.Get()), Is.EqualTo(previous.Item6));
        });

        var price = new ItemPriceCalculator();
        foreach (var definition in config.Items.Where(i => i.Group < 13 && i.ItemSlot is not null && !i.IsQuestItem && !i.IsAmmunition))
        {
            var item = new MUnique.OpenMU.Persistence.BasicModel.Item { Definition = definition };
            if (item.IsStackable())
            {
                continue;
            }

            foreach (var upgrade in new byte[] { 0, 5, 10, 15 })
            {
                item.Level = upgrade;
                var maximum = item.GetMaximumDurabilityOfOnePiece();
                item.Durability = maximum;
                var fullSale = price.CalculateNpcSalePrice(item, config);
                var purchase = price.CalculateNpcPurchasePrice(item, config);
                Assert.That(purchase, Is.InRange(7, 355));
                Assert.That(fullSale, Is.LessThan(purchase));
                Assert.That(price.CalculateNpcRepairPrice(item, true, config), Is.Zero);

                for (var damage = 0; damage <= maximum; damage++)
                {
                    item.Durability = maximum - damage;
                    var sale = price.CalculateNpcSalePrice(item, config);
                    var merchantRepair = price.CalculateNpcRepairPrice(item, true, config);
                    var fieldRepair = price.CalculateNpcRepairPrice(item, false, config);
                    Assert.That(merchantRepair, Is.GreaterThanOrEqualTo(fullSale - sale));
                    Assert.That(fieldRepair, Is.GreaterThanOrEqualTo(merchantRepair));
                }
            }
        }
    }

    /// <summary>Single player level-up awards and preseeded character totals share the same curve.</summary>
    [TestCase(1, 2, 4)]
    [TestCase(1, 49, 192)]
    [TestCase(1, 50, 197)]
    [TestCase(49, 50, 5)]
    [TestCase(50, 240, 950)]
    [TestCase(1, 240, 1147)]
    public void ProgressivePointsCoincideWithEachAward(int from, int to, int expected)
    {
        Assert.That(SoloTides.PointsFromLevels(from, to), Is.EqualTo(expected));
        Assert.That(Enumerable.Range(from + 1, to - from).Sum(SoloTides.PointsForLevel), Is.EqualTo(expected));
    }

    private static (Func<float> Get, float Before)[] Capture<T>(IEnumerable<T> entries, Func<T, float> read) =>
        entries.Distinct().Select(x => ((Func<float>)(() => read(x)), read(x))).ToArray();

    private static int CountChanges((Func<float> Get, float Before)[] entries)
    {
        var changed = 0;
        foreach (var (get, before) in entries)
        {
            var current = get();
            Assert.That(current, Is.LessThanOrEqualTo(before));
            changed += current < before ? 1 : 0;
        }

        return changed;
    }
}
