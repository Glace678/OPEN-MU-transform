// <copyright file="SoloTidesRecoveryTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.Persistence.InMemory;

/// <summary>Protects the resource, maximum and economy bounds of ordinary free-to-play supplies.</summary>
[TestFixture]
public class SoloTidesRecoveryTests
{
    /// <summary>Health, mana, shield and combination rewards change only the matching resource.</summary>
    [TestCase(0, 0, 38)]
    [TestCase(1, 0, 145)]
    [TestCase(2, 0, 290)]
    [TestCase(3, 0, 480)]
    [TestCase(4, 1, 92)]
    [TestCase(5, 1, 210)]
    [TestCase(6, 1, 365)]
    [TestCase(35, 2, 125)]
    [TestCase(37, 2, 347)]
    [TestCase(39, 0, 290)]
    [TestCase(39, 2, 236)]
    public void RulesAreBoundedAndRespectTheActiveProfile(short number, int index, int cap)
    {
        var provider = new InMemoryPersistenceContextProvider();
        using var context = provider.CreateNewContext();
        var config = context.CreateNew<GameConfiguration>();
        var item = new MUnique.OpenMU.Persistence.BasicModel.Item
        {
            Definition = new MUnique.OpenMU.Persistence.BasicModel.ItemDefinition { Group = 14, Number = number },
            Durability = 3,
        };

        var resource = new[] { Stats.CurrentHealth, Stats.CurrentMana, Stats.CurrentShield }[index];
        Assert.That(SoloTidesRecovery.TryGetRule(config, item, resource, out _), Is.False);
        foreach (var id in new[] { SoloBalance.ProfileAttributeId, SoloTides.ProfileAttributeId })
        {
            var marker = context.CreateNew<AttributeDefinition>(id, "Local test", "Not a production record");
            config.Attributes.Add(marker);
            config.GlobalBaseAttributeValues.Add(context.CreateNew<ConstValueAttribute>(1f, marker, AggregateType.AddRaw));
        }

        Assert.That(SoloTidesRecovery.TryGetRule(config, item, resource, out var rule), Is.True);
        Assert.That(rule.Apply(0, 10_000), Is.EqualTo(cap));
        Assert.That(rule.Apply(18, 20), Is.InRange(18, 20));
        Assert.That(rule.Apply(0, 0), Is.Zero);
        var group = number switch
        {
            >= 38 => BalanceV1.PotionGroup.Complex,
            >= 35 => BalanceV1.PotionGroup.Shield,
            >= 4 => BalanceV1.PotionGroup.Mana,
            _ => BalanceV1.PotionGroup.Health,
        };
        Assert.That(rule.Group, Is.EqualTo(group));
        var now = DateTime.UnixEpoch;
        var tracker = new PotionCooldownTracker();
        var duration = TimeSpan.FromSeconds(rule.CooldownSeconds);
        Assert.That(tracker.TryBegin(rule.Group, duration, now), Is.True);
        foreach (var other in Enum.GetValues<BalanceV1.PotionGroup>().Where(other => other != rule.Group))
        {
            Assert.That(tracker.TryBegin(other, duration, now), Is.True);
        }

        Assert.That(tracker.TryBegin(rule.Group, duration, now + duration - TimeSpan.FromTicks(1)), Is.False);
        Assert.That(tracker.TryBegin(rule.Group, duration, now + duration), Is.True);
        Assert.That(rule.CooldownSeconds, Is.InRange(1.0, 2.25));
        Assert.That(SoloTidesStarterSupplies.TryQuote(item, config, true, out var buy), Is.True);
        Assert.That(SoloTidesStarterSupplies.TryQuote(item, config, false, out var sell), Is.True);
        Assert.That(sell, Is.LessThan(buy));
        if (number < 38)
        {
            Assert.That(SoloTidesRecovery.TryGetRule(config, item, Stats.CurrentAbility, out _), Is.False);
        }
    }
}
