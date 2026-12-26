// <copyright file="MoneyDistributionTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Numerics;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.Pathfinding;
using NUnit.Framework;

/// <summary>
/// Tests for the distribution of a money drop between the players which earned it.
/// </summary>
[TestFixture]
public class MoneyDistributionTest
{
    private static readonly Point DropPosition = new(100, 100);

    /// <summary>
    /// Tests that the money is split proportionally to the experience each player gained,
    /// because the money amount is derived from that experience.
    /// </summary>
    [Test]
    public async Task SharesFollowExperienceProportionsAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);

        var shares = MoneyDistribution.CreateShares(1000, [new ExperienceShare(first, 800), new ExperienceShare(second, 200)]);

        Assert.That(shares.Count, Is.EqualTo(2));
        Assert.That(shares[0].Amount, Is.EqualTo(800u));
        Assert.That(shares[1].Amount, Is.EqualTo(200u));
    }

    /// <summary>
    /// Tests that the remainder of the integer division is not lost, so the shares always add up
    /// to the dropped amount.
    /// </summary>
    [Test]
    public async Task SharesAddUpToTheDroppedAmountAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        var third = await PlayerTestHelper.CreatePlayerAsync(first.GameContext).ConfigureAwait(false);

        var shares = MoneyDistribution.CreateShares(10, [new ExperienceShare(first, 1), new ExperienceShare(second, 1), new ExperienceShare(third, 1)]);

        Assert.That(shares.Sum(s => (long)s.Amount), Is.EqualTo(10));
    }

    /// <summary>
    /// Tests that the units lost to the integer division are spread over the shares which were cut
    /// the most, instead of always landing on the same player - which would favour them over many kills.
    /// </summary>
    [Test]
    public async Task RemainderIsSpreadInsteadOfAlwaysGoingToTheSamePlayerAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        var third = await PlayerTestHelper.CreatePlayerAsync(first.GameContext).ConfigureAwait(false);

        // 52 split between three equal contributors: 17 each leaves a remainder of 1.
        var shares = MoneyDistribution.CreateShares(52, [new ExperienceShare(first, 9), new ExperienceShare(second, 9), new ExperienceShare(third, 9)]);

        Assert.That(shares.Sum(s => (long)s.Amount), Is.EqualTo(52));
        Assert.That(shares.Max(s => s.Amount) - shares.Min(s => s.Amount), Is.LessThanOrEqualTo(1u));
    }

    /// <summary>
    /// Tests that a player who gained no experience from the kill gets no money from it.
    /// </summary>
    [Test]
    public async Task PlayerWithoutExperienceGetsNoShareAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);

        var shares = MoneyDistribution.CreateShares(8, [new ExperienceShare(first, 0), new ExperienceShare(second, 1)]);

        Assert.That(shares[0].Amount, Is.EqualTo(0u));
        Assert.That(shares[1].Amount, Is.EqualTo(8u));
    }

    /// <summary>
    /// Tests that a player without a party gets the money multiplied by their money rate.
    /// </summary>
    [Test]
    public async Task SoloPickUpAppliesMoneyRateAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        player.Money = 0;
        SetMoneyRate(player, 2.0f);

        var money = new DroppedMoney(100, DropPosition, player.CurrentMap!);

        Assert.That(await money.TryPickUpByAsync(player).ConfigureAwait(false), Is.True);
        Assert.That(player.Money, Is.EqualTo(200));
    }

    /// <summary>
    /// Tests that the pick up clamp is calculated on the amount *after* the money rate was applied.
    /// Clamping the raw amount would let the player exceed the maximum inventory money.
    /// </summary>
    [Test]
    public async Task SoloPickUpClampsAfterApplyingMoneyRateAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = 150;
        player.GameContext.Configuration.ClampMoneyOnPickup = true;
        player.Money = 0;
        SetMoneyRate(player, 2.0f);

        var money = new DroppedMoney(100, DropPosition, player.CurrentMap!);

        Assert.That(await money.TryPickUpByAsync(player).ConfigureAwait(false), Is.True);
        Assert.That(player.Money, Is.EqualTo(150));
    }

    /// <summary>
    /// Tests that every party member receives exactly the share which was reserved for them.
    /// </summary>
    [Test]
    public async Task PartyPickUpPaysReservedSharesAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        await CreatePartyAsync(first, second).ConfigureAwait(false);

        var money = new DroppedMoney(1000, DropPosition, first.CurrentMap!, [new MoneyShare(first, 800), new MoneyShare(second, 200)]);

        Assert.That(await money.TryPickUpByAsync(first).ConfigureAwait(false), Is.True);
        Assert.That(first.Money, Is.EqualTo(800));
        Assert.That(second.Money, Is.EqualTo(200));
    }

    /// <summary>
    /// Tests that the money rate of a party member is applied exactly once, on their own share.
    /// It used to be applied twice: once for the killer when the drop was created, and once for
    /// the receiver when it was picked up.
    /// </summary>
    [Test]
    public async Task PartyPickUpAppliesEachMembersOwnRateOnceAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        await CreatePartyAsync(first, second).ConfigureAwait(false);
        SetMoneyRate(first, 2.0f);

        var money = new DroppedMoney(200, DropPosition, first.CurrentMap!, [new MoneyShare(first, 100), new MoneyShare(second, 100)]);

        Assert.That(await money.TryPickUpByAsync(first).ConfigureAwait(false), Is.True);
        Assert.That(first.Money, Is.EqualTo(200));
        Assert.That(second.Money, Is.EqualTo(100));
    }

    /// <summary>
    /// Tests that the share of a player who is not eligible anymore - because they left the party,
    /// logged out or went to another map - is given to the remaining members instead of being lost.
    /// </summary>
    [Test]
    public async Task PartyPickUpRedistributesShareOfIneligiblePlayerAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        await CreatePartyAsync(first).ConfigureAwait(false);

        // 'second' never joined the party, so it can't receive its share.
        var money = new DroppedMoney(200, DropPosition, first.CurrentMap!, [new MoneyShare(first, 100), new MoneyShare(second, 100)]);

        Assert.That(await money.TryPickUpByAsync(first).ConfigureAwait(false), Is.True);
        Assert.That(first.Money, Is.EqualTo(200));
        Assert.That(second.Money, Is.EqualTo(0));
    }

    /// <summary>
    /// Tests that the pick up clamp is honoured for each party member separately. A member at the
    /// money limit used to silently lose their share, because the clamp was only applied for solo pick ups.
    /// </summary>
    [Test]
    public async Task PartyPickUpHonoursClampPerMemberAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        await CreatePartyAsync(first, second).ConfigureAwait(false);
        first.GameContext.Configuration.MaximumInventoryMoney = 150;
        first.GameContext.Configuration.ClampMoneyOnPickup = true;
        first.Money = 100;
        second.Money = 0;

        var money = new DroppedMoney(200, DropPosition, first.CurrentMap!, [new MoneyShare(first, 100), new MoneyShare(second, 100)]);

        Assert.That(await money.TryPickUpByAsync(first).ConfigureAwait(false), Is.True);
        Assert.That(first.Money, Is.EqualTo(150));
        Assert.That(second.Money, Is.EqualTo(100));
    }

    /// <summary>
    /// Tests that money without reserved shares - for example the fixed amount of an item box -
    /// is still split equally between the party members.
    /// </summary>
    [Test]
    public async Task MoneyWithoutSharesIsSplitEquallyAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        await CreatePartyAsync(first, second).ConfigureAwait(false);

        var money = new DroppedMoney(200, DropPosition, first.CurrentMap!);

        Assert.That(await money.TryPickUpByAsync(first).ConfigureAwait(false), Is.True);
        Assert.That(first.Money, Is.EqualTo(100));
        Assert.That(second.Money, Is.EqualTo(100));
    }

    /// <summary>
    /// Tests that the drop is not consumed when no party member could take anything, so it stays
    /// available instead of being lost.
    /// </summary>
    [Test]
    public async Task PartyPickUpKeepsMoneyAvailableWhenNobodyCanTakeItAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        await CreatePartyAsync(first, second).ConfigureAwait(false);
        first.GameContext.Configuration.MaximumInventoryMoney = 100;
        first.Money = 100;
        second.Money = 100;

        var money = new DroppedMoney(200, DropPosition, first.CurrentMap!, [new MoneyShare(first, 100), new MoneyShare(second, 100)]);

        Assert.That(await money.TryPickUpByAsync(first).ConfigureAwait(false), Is.False);
        Assert.That(first.Money, Is.EqualTo(100));
        Assert.That(second.Money, Is.EqualTo(100));
    }

    /// <summary>
    /// Tests that <see cref="MoneyDistribution.SplitByWeight"/> does not overflow 64-bit arithmetic
    /// when multiplying large amounts by large weights.
    /// </summary>
    [Test]
    public void SplitByWeightDoesNotOverflowOnLargeAmountAndWeights()
    {
        var shares = MoneyDistribution.SplitByWeight(2_000_000_000u, [5_000_000_000L, 5_000_000_000L]);

        Assert.That(shares, Is.EqualTo(new[] { 1_000_000_000u, 1_000_000_000u }));
        Assert.That(SumShares(shares), Is.EqualTo(2_000_000_000UL));

        var maxShares = MoneyDistribution.SplitByWeight(uint.MaxValue, [long.MaxValue, long.MaxValue]);

        Assert.That(maxShares, Is.EqualTo(new[] { 2_147_483_648u, 2_147_483_647u }));
        Assert.That(SumShares(maxShares), Is.EqualTo((ulong)uint.MaxValue));
    }

    /// <summary>
    /// Tests that negative weights are treated as zero and all-zero weights split evenly with
    /// remainders going to the earliest indices.
    /// </summary>
    [Test]
    public void SplitByWeightHandlesNegativeAndZeroWeights()
    {
        var mixedShares = MoneyDistribution.SplitByWeight(100u, [-5L, 1L, 3L]);
        Assert.That(mixedShares, Is.EqualTo(new[] { 0u, 25u, 75u }));

        var zeroWeightShares = MoneyDistribution.SplitByWeight(10u, [0L, -1L, long.MinValue]);
        Assert.That(zeroWeightShares, Is.EqualTo(new[] { 4u, 3u, 3u }));
    }

    /// <summary>
    /// Tests that an extreme finite <see cref="Stats.MoneyAmountRate"/> saturates to
    /// <see cref="int.MaxValue"/> instead of overflowing to <see cref="long.MinValue"/>.
    /// </summary>
    [Test]
    public async Task TryPaySaturatesOnExtremeMoneyAmountRateAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        player.GameContext.Configuration.ClampMoneyOnPickup = true;
        player.Money = 0;
        SetMoneyRateUnchecked(player, 1e20f);

        Assert.That(MoneyDistribution.TryPay(player, 100u), Is.True);
        Assert.That(player.Money, Is.EqualTo(int.MaxValue));
    }

    /// <summary>
    /// Tests that non-finite or non-positive <see cref="Stats.MoneyAmountRate"/> values are
    /// rejected safely without altering player money.
    /// </summary>
    /// <param name="rate">The invalid money rate to test.</param>
    [TestCase(float.NaN)]
    [TestCase(float.PositiveInfinity)]
    [TestCase(float.NegativeInfinity)]
    [TestCase(0.0f)]
    [TestCase(-2.0f)]
    public async Task TryPayRejectsInvalidMoneyAmountRatesAsync(float rate)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        player.Money = 0;
        SetInvalidMoneyRate(player, rate);

        Assert.That(MoneyDistribution.TryPay(player, 100u), Is.False);
        Assert.That(player.Money, Is.EqualTo(0));
    }

    /// <summary>
    /// Tests that <see cref="MoneyDistribution.TryPayShares"/> saturates intermediate sums for
    /// forfeited and unpaid amounts instead of wrapping around <see cref="uint.MaxValue"/>.
    /// </summary>
    [Test]
    public async Task TryPaySharesSaturatesForfeitedAndUnpaidSumsAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        var third = await PlayerTestHelper.CreatePlayerAsync(first.GameContext).ConfigureAwait(false);
        first.GameContext.Configuration.ClampMoneyOnPickup = true;
        third.Money = 0;

        var shares = new[]
        {
            new MoneyShare(first, 3_000_000_000u),
            new MoneyShare(second, 3_000_000_000u),
            new MoneyShare(third, 3_000_000_000u),
        };

        Assert.That(MoneyDistribution.TryPayShares(shares, player => ReferenceEquals(player, first)), Is.True);
        Assert.That(first.Money, Is.EqualTo(int.MaxValue));
    }

    /// <summary>
    /// Tests that <see cref="MoneyDistribution.TryPayShares"/> saturates newly forfeited sums when
    /// multiple players reject large shares during payment.
    /// </summary>
    [Test]
    public async Task TryPaySharesSaturatesNewlyForfeitedSumsAsync()
    {
        var (first, second) = await CreateTwoPlayersAsync().ConfigureAwait(false);
        var third = await PlayerTestHelper.CreatePlayerAsync(first.GameContext).ConfigureAwait(false);
        first.GameContext.Configuration.ClampMoneyOnPickup = false;
        first.Money = int.MaxValue;
        second.Money = int.MaxValue;
        third.Money = 0;

        var shares = new[]
        {
            new MoneyShare(first, 2_500_000_000u),
            new MoneyShare(second, 2_500_000_000u),
            new MoneyShare(third, 0u),
        };

        Assert.That(MoneyDistribution.TryPayShares(shares, _ => true), Is.True);
        Assert.That(third.Money, Is.EqualTo(int.MaxValue));
    }

    /// <summary>
    /// Tests exact Zen conservation and largest-remainder parity against a
    /// <see cref="BigInteger"/> reference across 10,000 fixed-seed cases.
    /// </summary>
    [Test]
    public void SplitByWeightMatchesBigIntegerReferenceAcrossFixedSeedCases()
    {
        var random = new Random(20260505);
        for (int iteration = 0; iteration < 10_000; iteration++)
        {
            var amount = NextRandomAmount(random, iteration);
            var weights = NextRandomWeights(random, iteration);

            var actual = MoneyDistribution.SplitByWeight(amount, weights);
            var expected = SplitByWeightReference(amount, weights);

            Assert.That(SumShares(actual), Is.EqualTo((ulong)amount), $"Conservation failed at iteration {iteration}");
            Assert.That(actual, Is.EqualTo(expected), $"Parity mismatch at iteration {iteration}");
        }
    }

    private static uint NextRandomAmount(Random random, int iteration) =>
        (iteration % 4) switch
        {
            0 => (uint)random.Next(0, 10_000),
            1 => (uint)random.NextInt64(1_000_000_000L, (long)uint.MaxValue + 1),
            2 => uint.MaxValue - (uint)random.Next(0, 100),
            _ => (uint)random.NextInt64(0, (long)uint.MaxValue + 1),
        };

    private static long[] NextRandomWeights(Random random, int iteration)
    {
        var count = random.Next(1, 9);
        var weights = new long[count];
        for (int i = 0; i < count; i++)
        {
            weights[i] = (iteration % 5) switch
            {
                0 => random.Next(-5, 50),
                1 => random.NextInt64(1_000_000_000L, long.MaxValue),
                2 => 0L,
                3 => random.Next(0, 2) == 0 ? long.MaxValue : random.Next(-100, 100),
                _ => random.NextInt64(-1_000_000L, 10_000_000_000L),
            };
        }

        return weights;
    }

    private static uint[] SplitByWeightReference(uint amount, IReadOnlyList<long> weights)
    {
        var result = new uint[weights.Count];
        if (weights.Count == 0 || amount == 0)
        {
            return result;
        }

        var totalWeight = BigInteger.Zero;
        foreach (var weight in weights)
        {
            if (weight > 0)
            {
                totalWeight += weight;
            }
        }

        var remainders = new BigInteger[weights.Count];
        uint distributed = 0;
        for (int i = 0; i < weights.Count; i++)
        {
            if (totalWeight > 0)
            {
                var positiveWeight = weights[i] > 0 ? new BigInteger(weights[i]) : BigInteger.Zero;
                var numerator = new BigInteger(amount) * positiveWeight;
                result[i] = (uint)(numerator / totalWeight);
                remainders[i] = numerator % totalWeight;
            }
            else
            {
                result[i] = amount / (uint)weights.Count;
                remainders[i] = BigInteger.One;
            }

            distributed += result[i];
        }

        DistributeReferenceRemainders(result, remainders, amount - distributed);
        return result;
    }

    private static void DistributeReferenceRemainders(uint[] result, BigInteger[] remainders, uint rest)
    {
        for (uint remaining = rest; remaining > 0; remaining--)
        {
            var pick = -1;
            for (int i = 0; i < remainders.Length; i++)
            {
                if (remainders[i] > 0 && (pick < 0 || remainders[i] > remainders[pick]))
                {
                    pick = i;
                }
            }

            if (pick < 0)
            {
                break;
            }

            result[pick]++;
            remainders[pick] = BigInteger.Zero;
        }
    }

    private static ulong SumShares(IReadOnlyList<uint> shares)
    {
        ulong sum = 0;
        foreach (var share in shares)
        {
            sum += share;
        }

        return sum;
    }

    private static void SetMoneyRateUnchecked(Player player, float rate)
    {
        player.Attributes!.AddElement(new SimpleElement(rate, AggregateType.Multiplicate), Stats.MoneyAmountRate);
    }

    private static void SetInvalidMoneyRate(Player player, float rate)
    {
        var attributes = player.Attributes!;
        if (float.IsNaN(rate))
        {
            attributes.AddElement(new SimpleElement(float.MaxValue, AggregateType.AddRaw), Stats.MoneyAmountRate);
            attributes.AddElement(new SimpleElement(float.MaxValue, AggregateType.AddRaw), Stats.MoneyAmountRate);
            attributes.AddElement(new SimpleElement(-float.MaxValue, AggregateType.AddFinal), Stats.MoneyAmountRate);
            attributes.AddElement(new SimpleElement(-float.MaxValue, AggregateType.AddFinal), Stats.MoneyAmountRate);
            Assert.That(float.IsNaN(attributes[Stats.MoneyAmountRate]), Is.True, "test setup: expected NaN rate");
            return;
        }

        if (float.IsPositiveInfinity(rate))
        {
            attributes.AddElement(new SimpleElement(1e20f, AggregateType.Multiplicate), Stats.MoneyAmountRate);
            attributes.AddElement(new SimpleElement(1e20f, AggregateType.Multiplicate), Stats.MoneyAmountRate);
            Assert.That(
                float.IsPositiveInfinity(attributes[Stats.MoneyAmountRate]),
                Is.True,
                "test setup: expected +Infinity rate");
            return;
        }

        if (float.IsNegativeInfinity(rate))
        {
            attributes.AddElement(new SimpleElement(-1e20f, AggregateType.Multiplicate), Stats.MoneyAmountRate);
            attributes.AddElement(new SimpleElement(1e20f, AggregateType.Multiplicate), Stats.MoneyAmountRate);
            Assert.That(
                float.IsNegativeInfinity(attributes[Stats.MoneyAmountRate]),
                Is.True,
                "test setup: expected -Infinity rate");
            return;
        }

        attributes.AddElement(new SimpleElement(rate, AggregateType.Multiplicate), Stats.MoneyAmountRate);
        Assert.That(attributes[Stats.MoneyAmountRate], Is.EqualTo(rate), "test setup: expected non-positive rate");
    }

    private static void SetMoneyRate(Player player, float rate)
    {
        player.Attributes!.AddElement(new SimpleElement(rate, AggregateType.Multiplicate), Stats.MoneyAmountRate);
        Assert.That(
            player.Attributes[Stats.MoneyAmountRate],
            Is.EqualTo(rate).Within(0.001f),
            "test setup: the money rate was not applied as expected");
    }

    private static async ValueTask<Party> CreatePartyAsync(params Player[] members)
    {
        var party = new Party(new PartyManager(5, new NullLogger<Party>()), 5, new NullLogger<Party>());
        foreach (var member in members)
        {
            await party.AddAsync(member).ConfigureAwait(false);
        }

        return party;
    }

    private static async ValueTask<(Player First, Player Second)> CreateTwoPlayersAsync()
    {
        var first = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        first.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        first.Money = 0;

        var second = await PlayerTestHelper.CreatePlayerAsync(first.GameContext).ConfigureAwait(false);
        second.Money = 0;

        Assert.That(first.CurrentMap, Is.Not.Null, "test setup: the players need a map");
        Assert.That(second.CurrentMap, Is.SameAs(first.CurrentMap), "test setup: the players need to be on the same map");
        Assert.That(first.IsAtSafezone(), Is.False, "test setup: the players must not be at a safezone");

        return (first, second);
    }
}
