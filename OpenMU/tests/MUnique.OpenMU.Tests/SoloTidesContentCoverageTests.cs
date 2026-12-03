// <copyright file="SoloTidesContentCoverageTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Text.Json;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Resets;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.Updates;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Coverage of the loaded optional-content settings and compact transaction limits.</summary>
[TestFixture]
public class SoloTidesContentCoverageTests
{
    /// <summary>Installs once on the actual S6 data, not an invented set of items or spells.</summary>
    [Test]
    public async Task ActualOptionalContentHasStableRedesignAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false).ConfigureAwait(false);
        using var read = provider.CreateNewConfigurationContext();
        var config = (await read.GetAsync<GameConfiguration>().ConfigureAwait(false)).Single();
        using var write = provider.CreateNewContext(config);
        new SoloBalanceInitializer(write, config).Initialize();
        await new SoloCombatBalanceSeason6UpdatePlugIn().ApplyUpdateAsync(write, config).ConfigureAwait(false);

        var quests = config.Monsters.SelectMany(m => m.Quests).Distinct().ToArray();
        var warpFees = Watch(config.WarpList, w => w.Costs);
        var gates = Watch(config.Maps.SelectMany(m => m.EnterGates), g => g.LevelRequirement);
        var eventFees = Watch(config.MiniGameDefinitions, m => m.EntranceFee);
        var eventAmounts = Watch(config.MiniGameDefinitions.SelectMany(m => m.Rewards), reward => reward.RewardAmount);
        var questFees = Watch(quests, q => q.RequiredStartMoney);
        var requiredKills = Watch(quests.SelectMany(q => q.RequiredMonsterKills), req => req.MinimumNumber);
        var requiredItems = Watch(quests.SelectMany(q => q.RequiredItems), req => req.MinimumNumber);
        var guaranteedDrops = config.DropItemGroups.Where(g => g.Chance >= 1).ToArray();
        var weights = Watch(config.DropItemGroups, g => g.Chance);
        var masters = config.Skills.Where(s => s.MasterDefinition is { MaximumLevel: > 0 }).ToArray();
        var masterValues = masters.Select(skill => new SkillEntry { Skill = skill, Level = skill.MasterDefinition!.MaximumLevel })
            .Select(entry => (Entry: entry, Formula: entry.Skill!.MasterDefinition!.ValueFormula, Value: entry.CalculateValue()))
            .ToArray();
        Assert.That(SoloTidesInitializer.TryInstall(write, config), Is.True);

        var masterChanged = 0;
        foreach (var (entry, formula, value) in masterValues)
        {
            if (entry.Skill!.MasterDefinition!.ValueFormula == formula)
            {
                continue;
            }

            masterChanged++;
            if (float.IsFinite(value))
            {
                Assert.That(entry.CalculateValue(), Is.EqualTo(value * 0.74f).Within(0.0005f));
            }
        }

        var report = new
        {
            warpFees = Changes(warpFees),
            walkingGates = Changes(gates),
            eventFees = Changes(eventFees),
            eventRewards = Changes(eventAmounts),
            questFees = Changes(questFees),
            killGoals = Changes(requiredKills),
            itemGoals = Changes(requiredItems),
            dropWeights = Changes(weights),
            masterFormulas = masterChanged,
        };
        TestContext.Progress.WriteLine("SOLO_TIDES_OPTIONAL " + JsonSerializer.Serialize(report));
        Assert.That(report.walkingGates, Is.Positive);
        Assert.That(report.killGoals, Is.Positive);
        Assert.That(report.dropWeights, Is.Positive);
        Assert.That(report.masterFormulas, Is.Positive);
        Assert.That(report.eventRewards, Is.Positive);
        Assert.That(guaranteedDrops.All(g => g.Chance >= 1), Is.True);
        Assert.That(config.PlugInConfigurations.Any(p => p.TypeId == typeof(ResetFeaturePlugIn).GUID && p.IsActive), Is.False,
            "Reset-based progression must not gate the default campaign.");

        var expected = config.WarpList.Select(w => (w.Costs, w.LevelRequirement)).ToArray();
        Assert.That(SoloTidesInitializer.TryInstall(write, config), Is.False);
        Assert.That(config.WarpList.Select(w => (w.Costs, w.LevelRequirement)), Is.EqualTo(expected));
    }

    /// <summary>Free repeat clicks cannot mint XP/Zen; ordinary recipe fees preserve their low and high limits.</summary>
    [Test]
    public void OptionalTransactionsAreBounded()
    {
        var experience = new long[] { 0, 0, 100, 400, 1000, 2000 };
        var quest = new Basic.QuestDefinition { MinimumCharacterLevel = 3, Repeatable = true };
        Assert.That(SoloTidesContentEconomy.QuestExperience(quest, 100_000, experience), Is.Zero);
        Assert.That(SoloTidesContentEconomy.QuestMoney(quest, 100_000), Is.Zero);
        quest.RequiredMonsterKills.Add(new Basic.QuestMonsterKillRequirement { MinimumNumber = 3 });
        Assert.That(SoloTidesContentEconomy.QuestExperience(quest, 100_000, experience), Is.EqualTo(510));
        Assert.That(SoloTidesContentEconomy.QuestMoney(quest, 100_000), Is.EqualTo(27));
        quest.Repeatable = false;
        Assert.That(SoloTidesContentEconomy.QuestExperience(quest, 100_000, experience), Is.EqualTo(1200));
        Assert.That(SoloTidesContentEconomy.CraftFee(0), Is.Zero);
        Assert.That(SoloTidesContentEconomy.CraftFee(1), Is.EqualTo(1));
        Assert.That(SoloTidesContentEconomy.CraftFee(1_000_000), Is.LessThan(1000));
    }

    /// <summary>Opening deaths have no wallet/XP loss; high-level mastery remains bounded.</summary>
    [Test]
    public void DeathAndMasterGrowthHaveNoOverflowOrEarlyPenalty()
    {
        Assert.That(SoloTidesContentEconomy.DeathWalletLoss(int.MaxValue, 12, false), Is.Zero);
        Assert.That(SoloTidesContentEconomy.DeathWalletLoss(int.MaxValue, 240, false), Is.EqualTo(82));
        Assert.That(SoloTidesContentEconomy.DeathWalletLoss(int.MaxValue, 400, true), Is.EqualTo(120));
        Assert.That(SoloTidesContentEconomy.DeathWalletLoss(10, 240, false), Is.Zero);
        Assert.That(SoloTidesContentEconomy.DeathExperienceLossPercentage(12, false), Is.Zero);
        Assert.That(SoloTidesContentEconomy.DeathExperienceLossPercentage(400, false), Is.EqualTo(0.8).Within(0.0001));
        Assert.That(SoloTidesContentEconomy.DeathExperienceLossPercentage(40, true), Is.EqualTo(0.45));

        var master = new long[] { 0, 35_278_500, 72_000_000, 119_000_000 };
        Assert.That(SoloTidesStarterExperience.GetNominalMasterReward(master, 0, 210, false), Is.Positive);
        Assert.That(SoloTidesStarterExperience.GetNominalMasterReward(master, 0, 210, true),
            Is.GreaterThan(SoloTidesStarterExperience.GetNominalMasterReward(master, 0, 210, false)));
        Assert.That(SoloTidesStarterExperience.GetNominalMasterReward([0, long.MaxValue], 0, 252, true), Is.EqualTo(4_500_000));
        Assert.That(SoloTidesStarterExperience.GetNominalMasterReward([], 0, 252, true), Is.Zero);
    }

    private static (Func<double> Get, double Before)[] Watch<T>(IEnumerable<T> entries, Func<T, double> read)
        => entries.Distinct().Select(entry => ((Func<double>)(() => read(entry)), read(entry))).ToArray();

    private static int Changes((Func<double> Get, double Before)[] entries)
        => entries.Count(x => x.Get() != x.Before);
}
