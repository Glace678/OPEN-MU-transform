// <copyright file="ProfileFlagCacheTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections.ObjectModel;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using BasicAttributeDefinition = MUnique.OpenMU.Persistence.BasicModel.AttributeDefinition;
using BasicConstValueAttribute = MUnique.OpenMU.Persistence.BasicModel.ConstValueAttribute;
using BasicGameConfiguration = MUnique.OpenMU.Persistence.BasicModel.GameConfiguration;

/// <summary>
/// Tests for <see cref="ProfileFlagCache"/> and its integration with
/// <see cref="BalanceV1"/>, <see cref="SoloBalance"/>, and <see cref="SoloTides"/>.
/// </summary>
[TestFixture]
public class ProfileFlagCacheTests
{
    /// <summary>Verifies flag parity and exact value predicates for all three gameplay profiles.</summary>
    [Test]
    public void ProfileFlagPredicatesMatchExpectedValues()
    {
        var config = new BasicGameConfiguration();
        Assert.Multiple(() =>
        {
            Assert.That(BalanceV1.IsEnabled(config), Is.False);
            Assert.That(SoloBalance.IsEnabled(config), Is.False);
            Assert.That(SoloTides.IsEnabled(config), Is.False);
        });

        // Values below 1 do not enable any profile.
        config.GlobalBaseAttributeValues.Add(CreateBasicMarker(BalanceV1.ProfileAttributeId, 0.99f));
        config.GlobalBaseAttributeValues.Add(CreateBasicMarker(SoloBalance.ProfileAttributeId, 0f));
        config.GlobalBaseAttributeValues.Add(CreateBasicMarker(SoloTides.ProfileAttributeId, 1f));
        Assert.Multiple(() =>
        {
            Assert.That(BalanceV1.IsEnabled(config), Is.False);
            Assert.That(SoloBalance.IsEnabled(config), Is.False);
            Assert.That(SoloTides.IsEnabled(config), Is.False, "SoloTides requires SoloBalance.");
        });

        // BalanceV1 and SoloBalance accept Value >= 1; SoloTides requires exact Value == 1.
        config.GlobalBaseAttributeValues.Clear();
        config.GlobalBaseAttributeValues.Add(CreateBasicMarker(BalanceV1.ProfileAttributeId, 2f));
        config.GlobalBaseAttributeValues.Add(CreateBasicMarker(SoloBalance.ProfileAttributeId, 2f));
        config.GlobalBaseAttributeValues.Add(CreateBasicMarker(SoloTides.ProfileAttributeId, 2f));
        Assert.Multiple(() =>
        {
            Assert.That(BalanceV1.IsEnabled(config), Is.True);
            Assert.That(SoloBalance.IsEnabled(config), Is.True);
            Assert.That(SoloTides.IsEnabled(config), Is.False, "SoloTides requires Value == 1.");
        });

        // SoloTides marker placed before SoloBalance marker still enables SoloTides.
        config.GlobalBaseAttributeValues.Clear();
        config.GlobalBaseAttributeValues.Add(CreateBasicMarker(SoloTides.ProfileAttributeId, 1f));
        config.GlobalBaseAttributeValues.Add(CreateBasicMarker(SoloBalance.ProfileAttributeId, 1f));
        Assert.Multiple(() =>
        {
            Assert.That(BalanceV1.IsEnabled(config), Is.False);
            Assert.That(SoloBalance.IsEnabled(config), Is.True);
            Assert.That(SoloTides.IsEnabled(config), Is.True);
        });
    }

    /// <summary>Verifies null configurations, null collections, and null attribute definitions return false.</summary>
    [Test]
    public void NullInputsReturnFalseWithoutThrowing()
    {
        Assert.Multiple(() =>
        {
            Assert.That(BalanceV1.IsEnabled(null!), Is.False);
            Assert.That(SoloBalance.IsEnabled(null!), Is.False);
            Assert.That(SoloTides.IsEnabled(null), Is.False);
        });

        var nullCollectionConfig = new Mock<GameConfiguration>();
        nullCollectionConfig.Setup(c => c.GlobalBaseAttributeValues).Returns((ICollection<ConstValueAttribute>)null!);
        Assert.Multiple(() =>
        {
            Assert.That(BalanceV1.IsEnabled(nullCollectionConfig.Object), Is.False);
            Assert.That(SoloBalance.IsEnabled(nullCollectionConfig.Object), Is.False);
            Assert.That(SoloTides.IsEnabled(nullCollectionConfig.Object), Is.False);
        });

        var nullDefConfig = new BasicGameConfiguration();
        nullDefConfig.GlobalBaseAttributeValues.Add(new BasicConstValueAttribute(1f, null!, AggregateType.AddRaw));
        Assert.Multiple(() =>
        {
            Assert.That(BalanceV1.IsEnabled(nullDefConfig), Is.False);
            Assert.That(SoloBalance.IsEnabled(nullDefConfig), Is.False);
            Assert.That(SoloTides.IsEnabled(nullDefConfig), Is.False);
        });
    }

    /// <summary>Verifies immediate invalidation after Add, Remove, and Clear on CollectionAdapter.</summary>
    [Test]
    public void CollectionAdapterMutationsInvalidateImmediately()
    {
        var config = new BasicGameConfiguration();
        Assert.That(BalanceV1.IsEnabled(config), Is.False);
        Assert.That(SoloBalance.IsEnabled(config), Is.False);
        Assert.That(SoloTides.IsEnabled(config), Is.False);

        var balanceMarker = CreateBasicMarker(BalanceV1.ProfileAttributeId, 1f);
        config.GlobalBaseAttributeValues.Add(balanceMarker);
        Assert.That(BalanceV1.IsEnabled(config), Is.True);

        config.GlobalBaseAttributeValues.Remove(balanceMarker);
        Assert.That(BalanceV1.IsEnabled(config), Is.False);

        var soloMarker = CreateBasicMarker(SoloBalance.ProfileAttributeId, 1f);
        var tidesMarker = CreateBasicMarker(SoloTides.ProfileAttributeId, 1f);
        config.GlobalBaseAttributeValues.Add(soloMarker);
        config.GlobalBaseAttributeValues.Add(tidesMarker);
        Assert.Multiple(() =>
        {
            Assert.That(SoloBalance.IsEnabled(config), Is.True);
            Assert.That(SoloTides.IsEnabled(config), Is.True);
        });

        config.GlobalBaseAttributeValues.Clear();
        Assert.Multiple(() =>
        {
            Assert.That(SoloBalance.IsEnabled(config), Is.False);
            Assert.That(SoloTides.IsEnabled(config), Is.False);
        });
    }

    /// <summary>Verifies immediate visibility of Add, Remove, and Clear on non-observable List collections.</summary>
    [Test]
    public void NonObservableListMutationsNeverReturnStaleFlags()
    {
        var list = new List<ConstValueAttribute>();
        var config = new Mock<GameConfiguration>();
        config.Setup(c => c.GlobalBaseAttributeValues).Returns(list);

        Assert.That(BalanceV1.IsEnabled(config.Object), Is.False);

        var balanceMarker = CreateMarker(BalanceV1.ProfileAttributeId, 1f);
        list.Add(balanceMarker);
        Assert.That(BalanceV1.IsEnabled(config.Object), Is.True);

        list.Remove(balanceMarker);
        Assert.That(BalanceV1.IsEnabled(config.Object), Is.False);

        list.Add(CreateMarker(SoloBalance.ProfileAttributeId, 1f));
        list.Add(CreateMarker(SoloTides.ProfileAttributeId, 1f));
        Assert.Multiple(() =>
        {
            Assert.That(SoloBalance.IsEnabled(config.Object), Is.True);
            Assert.That(SoloTides.IsEnabled(config.Object), Is.True);
        });

        list.Clear();
        Assert.Multiple(() =>
        {
            Assert.That(SoloBalance.IsEnabled(config.Object), Is.False);
            Assert.That(SoloTides.IsEnabled(config.Object), Is.False);
        });
    }

    /// <summary>Verifies explicit Invalidate refreshes flags even when underlying storage changed silently.</summary>
    [Test]
    public void ExplicitInvalidateRefreshesCachedFlags()
    {
        var config = new BasicGameConfiguration();
        Assert.That(BalanceV1.IsEnabled(config), Is.False);

        // Mutate the raw backing list directly so CollectionAdapter.CollectionChanged is bypassed.
        config.RawGlobalBaseAttributeValues.Add(CreateBasicMarker(BalanceV1.ProfileAttributeId, 1f));
        Assert.That(BalanceV1.IsEnabled(config), Is.False, "Cached value should still be served before Invalidate.");

        ProfileFlagCache.Invalidate(config);
        Assert.That(BalanceV1.IsEnabled(config), Is.True);

        // Null invalidation is a safe no-op.
        Assert.DoesNotThrow(() => ProfileFlagCache.Invalidate(null));
    }

    /// <summary>Verifies replacing the GlobalBaseAttributeValues collection instance refreshes subscriptions.</summary>
    [Test]
    public void CollectionReferenceReplacementRecomputesAndResubscribes()
    {
        var first = new ObservableCollection<ConstValueAttribute>
        {
            CreateMarker(BalanceV1.ProfileAttributeId, 1f),
        };
        var second = new ObservableCollection<ConstValueAttribute>();

        ICollection<ConstValueAttribute> active = first;
        var config = new Mock<GameConfiguration>();
        config.Setup(c => c.GlobalBaseAttributeValues).Returns(() => active);

        Assert.That(BalanceV1.IsEnabled(config.Object), Is.True);

        active = second;
        Assert.That(BalanceV1.IsEnabled(config.Object), Is.False);

        // Mutating the new collection invalidates the cache.
        second.Add(CreateMarker(SoloBalance.ProfileAttributeId, 1f));
        Assert.That(SoloBalance.IsEnabled(config.Object), Is.True);

        // Mutating the old collection does not disturb the new subscription.
        first.Clear();
        Assert.That(SoloBalance.IsEnabled(config.Object), Is.True);
    }

    private static BasicConstValueAttribute CreateBasicMarker(Guid id, float value)
    {
        var definition = new BasicAttributeDefinition(id, id.ToString(), string.Empty);
        return new BasicConstValueAttribute(value, definition, AggregateType.AddRaw);
    }

    private static ConstValueAttribute CreateMarker(Guid id, float value)
    {
        var definition = new AttributeDefinition(id, id.ToString(), string.Empty);
        return new ConstValueAttribute(value, definition, AggregateType.AddRaw);
    }
}
