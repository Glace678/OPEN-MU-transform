// <copyright file="SoloTidesStarterSuppliesTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Persistence.InMemory;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Regression tests for the new opening supply prices.</summary>
[TestFixture]
public class SoloTidesStarterSuppliesTests
{
    /// <summary>Ordinary stock is charged the exact Zen budget, not divided a second time.</summary>
    [TestCase(14, 1, 1, 2, 0)]
    [TestCase(14, 2, 3, 9, 3)]
    [TestCase(14, 4, 1, 2, 0)]
    [TestCase(14, 6, 3, 15, 5)]
    [TestCase(4, 15, 255, 6, 1)]
    [TestCase(4, 7, 150, 3, 1)]
    public void QuoteKnownSupplies(byte group, short number, int quantity, int cost, int resale)
    {
        var config = CreateConfiguration(true);
        var item = new Basic.Item
        {
            Definition = new Basic.ItemDefinition { Group = group, Number = number },
            Durability = quantity,
        };

        Assert.That(SoloTidesStarterSupplies.TryQuote(item, config, true, out var buyPrice), Is.True);
        Assert.That(buyPrice, Is.EqualTo(cost));
        Assert.That(SoloTidesStarterSupplies.TryQuote(item, config, false, out var sellPrice), Is.True);
        Assert.That(sellPrice, Is.EqualTo(resale));
        Assert.That(SoloTidesStarterSupplies.TryQuote(item, CreateConfiguration(false), true, out _), Is.False);
    }

    /// <summary>Partial resale never yields more than resale of the combined quantities.</summary>
    [TestCase(14, 1)]
    [TestCase(14, 6)]
    [TestCase(4, 15)]
    [TestCase(4, 7)]
    public void QuotesRemainNonInflationaryAtStackBoundaries(byte group, short number)
    {
        var config = CreateConfiguration(true);
        var item = new Basic.Item { Definition = new Basic.ItemDefinition { Group = group, Number = number } };

        var resale = new int[256];
        for (int n = 1; n < resale.Length; n++)
        {
            item.Durability = n;
            _ = SoloTidesStarterSupplies.TryQuote(item, config, true, out var buy);
            _ = SoloTidesStarterSupplies.TryQuote(item, config, false, out resale[n]);
            Assert.That(resale[n], Is.LessThan(buy));
        }

        for (int n = 1; n < resale.Length; n++)
        {
            for (int k = 1; k < n; k++)
            {
                Assert.That(resale[k] + resale[n - k], Is.LessThanOrEqualTo(resale[n]));
            }
        }
    }

    private static GameConfiguration CreateConfiguration(bool campaign)
    {
        var provider = new InMemoryPersistenceContextProvider();
        using var context = provider.CreateNewContext();
        var config = context.CreateNew<GameConfiguration>();
        AddMarker(SoloBalance.ProfileAttributeId, "Solo");
        if (campaign)
        {
            AddMarker(SoloTides.ProfileAttributeId, "Solo campaign");
        }

        return config;

        void AddMarker(Guid id, string name)
        {
            var definition = context.CreateNew<AttributeDefinition>(id, name, string.Empty);
            config.Attributes.Add(definition);
            config.GlobalBaseAttributeValues.Add(context.CreateNew<ConstValueAttribute>(1, definition, AggregateType.AddRaw));
        }
    }
}
