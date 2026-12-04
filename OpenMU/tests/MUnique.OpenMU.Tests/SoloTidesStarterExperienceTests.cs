// <copyright file="SoloTidesStarterExperienceTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.GameLogic;

/// <summary>Tests the early pacing envelope using the legacy normal progression table.</summary>
[TestFixture]
public class SoloTidesStarterExperienceTests
{
    /// <summary>The first individual creature cannot award a level on its own at the standard base rate.</summary>
    [Test]
    public void OpeningProgressIsMultipleKillsRatherThanOneKillPerLevel()
    {
        var thresholds = CreateOpeningThresholds();
        var xp = new[] { 2, 3, 4 }.Select(target => SoloTidesStarterExperience.GetNominalReward(thresholds, 1, target)).ToArray();
        foreach (var reward in xp)
        {
            var kills = Math.Ceiling((thresholds[2] - thresholds[1]) / reward);
            Assert.That(kills, Is.InRange(6, 9));
        }

        Assert.That(xp[0], Is.LessThan(xp[1]));
        Assert.That(xp[1], Is.LessThan(xp[2]));
        Assert.That(SoloTidesStarterExperience.GetNominalReward(thresholds, 140, 2),
            Is.LessThan(SoloTidesStarterExperience.GetNominalReward(thresholds, 10, 2)));
        Assert.That(SoloTidesStarterExperience.GetNominalReward(thresholds, 1, 48), Is.LessThan(xp[2]));
    }

    /// <summary>Checks all relevant ordinary levels, target ranks and group sizes for bounded rewards.</summary>
    [Test]
    public void EarlyRewardStaysFiniteAndCreatesOnlyOneBoundedPool()
    {
        var thresholds = CreateOpeningThresholds();
        for (var level = 1; level <= 400; level++)
        {
            for (var target = 1; target <= 48; target++)
            {
                var reward = SoloTidesStarterExperience.GetNominalReward(thresholds, level, target);
                Assert.That(reward, Is.InRange(1, 20000));
            }
        }

        for (var online = 1; online <= 500; online++)
        {
            var tide = SoloTidesPopulation.Tide(online);
            Assert.That(SoloTidesStarterExperience.GetPartyPoolMultiplier(1, tide), Is.EqualTo(1));
            for (var k = 2; k <= Math.Min(5, online); k++)
            {
                var total = SoloTidesStarterExperience.GetPartyPoolMultiplier(k, tide);
                Assert.That(total, Is.LessThan(k));
                Assert.That(total, Is.GreaterThan(1));
            }
        }
    }

    /// <summary>Near-tier alternatives are useful without inflating on-rank awards or rewarding trivial camps forever.</summary>
    [TestCase(88)]
    [TestCase(112)]
    [TestCase(213)]
    public void WorldShoulderNeverBeatsAnEvenMatch(int rank)
    {
        var linear = Enumerable.Range(0, 402).Select(level => (long)level * 100000).ToArray();
        double Get(double level, bool elite = false, bool boss = false) =>
            SoloTidesStarterExperience.GetWorldReward(linear, level, rank, elite, boss);
        var even = Get(rank);
        Assert.That(even, Is.EqualTo(100000 / (10 + (4 * Math.Pow(rank / 252.0, 1.25)))).Within(.001));
        var previous = even;
        for (int gap = 1; gap <= 70; gap++)
        {
            var next = Get(rank + gap);
            Assert.That(next, Is.LessThanOrEqualTo(previous));
            previous = next;
        }

        Assert.That(Get(rank + 19), Is.InRange(even * .48, even * .85));
        Assert.That(Get(rank + 70), Is.LessThan(even * .08));
        Assert.That(Get(rank + 16, elite: true), Is.GreaterThan(Get(rank + 16)));
        Assert.That(Get(rank + 16, boss: true), Is.GreaterThan(Get(rank + 16, elite: true)));
    }

    private static long[] CreateOpeningThresholds() =>
        Enumerable.Range(0, 402).Select(level => level switch
        {
            0 => 0L,
            < 256 => 10L * (level + 8) * (level - 1) * (level - 1),
            _ => (10L * (level + 8) * (level - 1) * (level - 1))
                + (1000L * (level - 247) * (level - 256) * (level - 256)),
        }).ToArray();
}
