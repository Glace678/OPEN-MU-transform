// <copyright file="DropWeightBoundaryTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Keep zero-weight exclusions and positive probability boundaries deterministic.
// Entry: Public monster and scripted drop generation through the production generator.
// Collaborators: Existing isolated drop fixtures, PlayerTestHelper and a counted random source.
// Invariant: Zero weights never win; positive results and random draw consumption stay unchanged.

namespace MUnique.OpenMU.Tests;

using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;

/// <summary>Exercises probability boundaries without duplicating the production selection algorithm.</summary>
[TestFixture]
public class DropWeightBoundaryTests
{
    /// <summary>Zero-only scripted groups produce neither money nor their configured effect.</summary>
    [TestCase(0.0)]
    [TestCase(double.Epsilon)]
    [TestCase(0.5)]
    public void ScriptedAllZeroGroupsDoNotDrop(double draw)
    {
        var randomizer = CreateRandomizer(draw);
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(false), randomizer.Object);
        var groups = new[] { CreateMoneyGroup(0, 11), CreateMoneyGroup(0, 22) };

        var (item, money, effect) = generator.GenerateItemDrop(groups);

        Assert.That(item, Is.Null);
        Assert.That(money, Is.Null);
        Assert.That(effect, Is.EqualTo(ItemDropEffect.Undefined));
        VerifyDraws(randomizer, 1);
    }

    /// <summary>Ascending scripted sorting must not give a zero-weight entry the zero endpoint.</summary>
    [Test]
    public void ScriptedZeroBeforePositiveGroupUsesPositiveAtZero()
    {
        var randomizer = CreateRandomizer(0);
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(false), randomizer.Object);
        var groups = new[] { CreateMoneyGroup(0.25, 22), CreateMoneyGroup(0, 11) };

        var (item, money, effect) = generator.GenerateItemDrop(groups);

        Assert.That(item, Is.Null);
        Assert.That(money, Is.EqualTo(22));
        Assert.That(effect, Is.EqualTo(ItemDropEffect.Fireworks));
        VerifyDraws(randomizer, 1);
    }

    /// <summary>Retains the existing inclusive positive thresholds and no-drop tail.</summary>
    [TestCase(0.0, 11)]
    [TestCase(0.25, 11)]
    [TestCase(0.25000000000000006, 22)]
    [TestCase(0.75, 22)]
    [TestCase(0.7500000000000001, 0)]
    public void ScriptedPositiveBoundariesAreUnchanged(double draw, int expectedMoney)
    {
        var randomizer = CreateRandomizer(draw);
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(false), randomizer.Object);
        var groups = new[] { CreateMoneyGroup(0.5, 22), CreateMoneyGroup(0.25, 11) };

        var (item, money, effect) = generator.GenerateItemDrop(groups);

        Assert.That(item, Is.Null);
        Assert.That(money ?? 0, Is.EqualTo(expectedMoney));
        var expectedEffect = expectedMoney == 0 ? ItemDropEffect.Undefined : ItemDropEffect.Fireworks;
        Assert.That(effect, Is.EqualTo(expectedEffect));
        VerifyDraws(randomizer, 1);
    }

    /// <summary>All-zero monster lists still consume the original draw for every allowed attempt.</summary>
    [TestCase(0.0)]
    [TestCase(double.Epsilon)]
    [TestCase(0.5)]
    public async Task MonsterAllZeroGroupsKeepOneDrawPerAttemptAsync(double draw)
    {
        var randomizer = CreateRandomizer(draw);
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(false), randomizer.Object);
        var monster = CreateMonster(3, SpecialItemType.Money, 0, 0);
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var (items, money) = await generator.GenerateItemDropsAsync(monster, 100, player).ConfigureAwait(false);

        Assert.That(items, Is.Empty);
        Assert.That(money, Is.Null);
        VerifyDraws(randomizer, 3);
    }

    /// <summary>Monster insertion order also excludes a leading zero-weight group.</summary>
    [Test]
    public async Task MonsterZeroBeforePositiveGroupUsesPositiveAtZeroAsync()
    {
        var randomizer = CreateRandomizer(0);
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(false), randomizer.Object);
        var monster = CreateMonster(1, SpecialItemType.None, 0, 0.25);
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var (items, money) = await generator.GenerateItemDropsAsync(monster, 100, player).ConfigureAwait(false);

        Assert.That(items, Is.Empty);
        Assert.That(money, Is.EqualTo(107));
        VerifyDraws(randomizer, 1);
    }

    /// <summary>Normal positive monster thresholds preserve their exact earlier-group tie behavior.</summary>
    [TestCase(0.0, false)]
    [TestCase(0.25, false)]
    [TestCase(0.25000000000000006, true)]
    [TestCase(0.75, true)]
    [TestCase(0.7500000000000001, false)]
    public async Task MonsterPositiveBoundariesAreUnchangedAsync(double draw, bool expectsMoney)
    {
        await AssertMonsterBoundaryAsync(draw, 0.25, 0.5, expectsMoney).ConfigureAwait(false);
    }

    /// <summary>Total weight above one keeps its existing normalized positive endpoints.</summary>
    [TestCase(0.0, false)]
    [TestCase(0.5, false)]
    [TestCase(0.5000000000000001, true)]
    [TestCase(0.9999999999999999, true)]
    public async Task MonsterNormalizedPositiveBoundariesAreUnchangedAsync(double draw, bool expectsMoney)
    {
        await AssertMonsterBoundaryAsync(draw, 0.75, 0.75, expectsMoney).ConfigureAwait(false);
    }

    /// <summary>BalanceV1 jewel draw skips leading zero and negative weights at rng = 0.0.</summary>
    [TestCase(0.0, 1.0)]
    [TestCase(-1.0, 1.0)]
    public async Task BalanceV1JewelSkipsLeadingNonPositiveWeightAtZeroAsync(double invalidChance, double validChance)
    {
        var randomizer = CreateBalanceV1JewelRandomizer(0.0, expectJewelDraw: true);
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(true), randomizer.Object);
        var monster = CreateBalanceV1JewelMonster(
            (13, invalidChance),
            (14, validChance));
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var (items, money) = await generator.GenerateItemDropsAsync(monster, 100, player).ConfigureAwait(false);

        Assert.That(money, Is.Null);
        Assert.That(items.Select(item => item.Definition!.Number), Is.EqualTo(new short[] { 14 }));
        VerifyBalanceV1JewelDraws(randomizer, expectJewelDraw: true);
    }

    /// <summary>BalanceV1 jewel draw ignores NaN and Infinity weights without falling through to them.</summary>
    [TestCase(1.0, double.NaN, 0.0)]
    [TestCase(1.0, double.NaN, 0.9999999999999999)]
    [TestCase(1.0, double.PositiveInfinity, 0.0)]
    [TestCase(1.0, double.NegativeInfinity, 0.9999999999999999)]
    [TestCase(1.0, 0.0, 0.9999999999999999)]
    public async Task BalanceV1JewelIgnoresTrailingInvalidWeightsAsync(
        double validChance, double invalidChance, double jewelDraw)
    {
        var randomizer = CreateBalanceV1JewelRandomizer(jewelDraw, expectJewelDraw: true);
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(true), randomizer.Object);
        var monster = CreateBalanceV1JewelMonster(
            (14, validChance),
            (16, invalidChance));
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var (items, money) = await generator.GenerateItemDropsAsync(monster, 100, player).ConfigureAwait(false);

        Assert.That(money, Is.Null);
        Assert.That(items.Select(item => item.Definition!.Number), Is.EqualTo(new short[] { 14 }));
        VerifyBalanceV1JewelDraws(randomizer, expectJewelDraw: true);
    }

    /// <summary>BalanceV1 jewel draw returns null without consuming RNG when no positive finite weight exists.</summary>
    [TestCase(0.0, 0.0)]
    [TestCase(-0.5, 0.0)]
    [TestCase(double.NaN, double.NaN)]
    [TestCase(double.PositiveInfinity, double.NegativeInfinity)]
    [TestCase(0.0, double.NaN)]
    public async Task BalanceV1JewelAllInvalidWeightsReturnNullWithoutRngAsync(double firstChance, double secondChance)
    {
        var randomizer = CreateBalanceV1JewelRandomizer(0.0, expectJewelDraw: false);
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(true), randomizer.Object);
        var monster = CreateBalanceV1JewelMonster(
            (13, firstChance),
            (14, secondChance));
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var (items, money) = await generator.GenerateItemDropsAsync(monster, 100, player).ConfigureAwait(false);

        Assert.That(money, Is.Null);
        Assert.That(items, Is.Empty);
        VerifyBalanceV1JewelDraws(randomizer, expectJewelDraw: false);
    }

    /// <summary>BalanceV1 positive finite jewel weights keep exact fixed-seed selection parity and RNG counts.</summary>
    [Test]
    public async Task BalanceV1JewelFixedSeedParityForPositiveWeightsAsync()
    {
        const int trials = 200;
        var expectedSource = new Random(20260405);
        var expectedCounts = new Dictionary<short, int> { [13] = 0, [14] = 0, [16] = 0 };
        var expectedSequence = new List<short>(trials);
        var weights = new (short Number, double Chance)[] { (13, 0.2), (14, 0.3), (16, 0.5) };
        var totalWeight = weights.Sum(entry => entry.Chance);
        for (var index = 0; index < trials; index++)
        {
            var threshold = expectedSource.NextDouble() * totalWeight;
            short chosen = weights[^1].Number;
            foreach (var entry in weights)
            {
                if (threshold < entry.Chance)
                {
                    chosen = entry.Number;
                    break;
                }

                threshold -= entry.Chance;
            }

            expectedSequence.Add(chosen);
            expectedCounts[chosen]++;
        }

        var actualSource = new Random(20260405);
        var drawStep = 0;
        var randomizer = new Mock<IRandomizer>(MockBehavior.Strict);
        randomizer.Setup(source => source.NextDouble()).Returns(() =>
        {
            var step = drawStep++ % 4;
            return step switch
            {
                0 => 0.0,
                1 => 0.9,
                2 => 0.0,
                _ => actualSource.NextDouble(),
            };
        });
        randomizer.Setup(source => source.NextInt(0, 1)).Returns(0);

        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(true), randomizer.Object);
        var monster = CreateBalanceV1JewelMonster(weights);
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var actualSequence = new List<short>(trials);
        for (var index = 0; index < trials; index++)
        {
            var (items, money) = await generator.GenerateItemDropsAsync(monster, 100, player).ConfigureAwait(false);
            Assert.That(money, Is.Null);
            actualSequence.Add(items.Single().Definition!.Number);
        }

        Assert.That(actualSequence, Is.EqualTo(expectedSequence));
        Assert.That(expectedCounts[13], Is.GreaterThan(0));
        Assert.That(expectedCounts[14], Is.GreaterThan(0));
        Assert.That(expectedCounts[16], Is.GreaterThan(0));
        randomizer.Verify(source => source.NextDouble(), Times.Exactly(trials * 4));
        randomizer.Verify(source => source.NextInt(0, 1), Times.Exactly(trials));
        randomizer.VerifyNoOtherCalls();
    }

    private static DropFixtureMonster CreateBalanceV1JewelMonster(params (short Number, double Chance)[] groups)
    {
        var monster = new DropFixtureMonster(1, 20);
        foreach (var (number, chance) in groups)
        {
            var jewel = new DropFixtureItem { Group = 14, Number = number, Durability = 1, MaximumItemLevel = 0 };
            monster.DropItemGroups.Add(new DropFixtureGroup(SpecialItemType.Jewel, chance, jewel));
        }

        return monster;
    }

    private static Mock<IRandomizer> CreateBalanceV1JewelRandomizer(double jewelDraw, bool expectJewelDraw)
    {
        var randomizer = new Mock<IRandomizer>(MockBehavior.Strict);
        var sequence = randomizer.SetupSequence(source => source.NextDouble())
            .Returns(0.0)
            .Returns(0.9)
            .Returns(0.0);
        if (expectJewelDraw)
        {
            sequence.Returns(jewelDraw);
            randomizer.Setup(source => source.NextInt(0, 1)).Returns(0);
        }

        return randomizer;
    }

    private static void VerifyBalanceV1JewelDraws(Mock<IRandomizer> randomizer, bool expectJewelDraw)
    {
        randomizer.Verify(source => source.NextDouble(), Times.Exactly(expectJewelDraw ? 4 : 3));
        if (expectJewelDraw)
        {
            randomizer.Verify(source => source.NextInt(0, 1), Times.Once);
        }

        randomizer.VerifyNoOtherCalls();
    }

    private static async Task AssertMonsterBoundaryAsync(
        double draw, double firstChance, double secondChance, bool expectsMoney)
    {
        var randomizer = CreateRandomizer(draw);
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(false), randomizer.Object);
        var monster = CreateMonster(1, SpecialItemType.None, firstChance, secondChance);
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var (items, money) = await generator.GenerateItemDropsAsync(monster, 100, player).ConfigureAwait(false);

        Assert.That(items, Is.Empty);
        Assert.That(money ?? 0, Is.EqualTo(expectsMoney ? 107 : 0));
        VerifyDraws(randomizer, 1);
    }

    private static DropFixtureMonster CreateMonster(
        byte attempts, SpecialItemType firstType, double firstChance, double secondChance)
    {
        var monster = new DropFixtureMonster(1, 20, destructible: true) { NumberOfMaximumItemDrops = attempts };
        monster.DropItemGroups.Add(new DropFixtureGroup(firstType, firstChance));
        monster.DropItemGroups.Add(new DropFixtureGroup(SpecialItemType.Money, secondChance));
        return monster;
    }

    private static ItemDropItemGroup CreateMoneyGroup(double chance, int money)
        => new()
        {
            Chance = chance,
            ItemType = SpecialItemType.Money,
            MoneyAmount = money,
            DropEffect = ItemDropEffect.Fireworks,
        };

    private static Mock<IRandomizer> CreateRandomizer(double draw)
    {
        var randomizer = new Mock<IRandomizer>(MockBehavior.Strict);
        randomizer.Setup(source => source.NextDouble()).Returns(draw);
        return randomizer;
    }

    private static void VerifyDraws(Mock<IRandomizer> randomizer, int expected)
    {
        randomizer.Verify(source => source.NextDouble(), Times.Exactly(expected));
        randomizer.VerifyNoOtherCalls();
    }
}
