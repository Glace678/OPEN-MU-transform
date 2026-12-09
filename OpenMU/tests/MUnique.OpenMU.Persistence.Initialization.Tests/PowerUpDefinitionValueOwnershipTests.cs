// <copyright file="PowerUpDefinitionValueOwnershipTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using Microsoft.EntityFrameworkCore;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.Persistence.EntityFramework;
using BasicPowerUp = MUnique.OpenMU.Persistence.BasicModel.PowerUpDefinitionValue;
using PersistentPowerUp = MUnique.OpenMU.Persistence.EntityFramework.Model.PowerUpDefinitionValue;

/// <summary>
/// Verifies ownership of the runtime constant and its persisted scalar values.
/// </summary>
[TestFixture]
internal class PowerUpDefinitionValueOwnershipTests
{
    /// <summary>Cloning preserves the configured values without sharing dependent attributes or observers.</summary>
    [Test]
    public void CloneCopiesConstantAndOwnsItsChangeGraph()
    {
        var source = new BasicPowerUp
        {
            Id = Guid.NewGuid(),
            Value = 2.5f,
            AggregateType = AggregateType.AddFinal,
            MaximumValue = 9f,
        };
        var sourceAttribute = CreateAttribute(source.ConstantValue);
        var sourceNotifications = 0;
        source.ConstantValue.ValueChanged += (_, _) => sourceNotifications++;

        var clone = (BasicPowerUp)source.Clone(new GameConfiguration());
        Assert.That(clone.Id, Is.EqualTo(source.Id));
        Assert.That(clone.MaximumValue, Is.EqualTo(9f));
        Assert.That(clone.ConstantValue, Is.Not.SameAs(source.ConstantValue));
        Assert.That(clone.AggregateType, Is.EqualTo(AggregateType.AddFinal));
        Assert.That(clone.Value, Is.EqualTo(2.5f));

        var cloneAttribute = CreateAttribute(clone.ConstantValue);
        var cloneNotifications = 0;
        clone.ConstantValue.ValueChanged += (sender, _) =>
        {
            Assert.That(sender, Is.SameAs(clone.ConstantValue));
            cloneNotifications++;
        };
        Assert.That(sourceAttribute.Value, Is.EqualTo(2.5f));
        Assert.That(cloneAttribute.Value, Is.EqualTo(2.5f));

        clone.Value = 5f;
        clone.AggregateType = AggregateType.AddRaw;
        Assert.That(cloneNotifications, Is.EqualTo(2));
        Assert.That(sourceNotifications, Is.Zero);
        Assert.That(source.AggregateType, Is.EqualTo(AggregateType.AddFinal));
        Assert.That(sourceAttribute.Value, Is.EqualTo(2.5f));
        Assert.That(cloneAttribute.Value, Is.EqualTo(5f));

        source.Value = 3f;
        Assert.That(sourceNotifications, Is.EqualTo(1));
        Assert.That(cloneNotifications, Is.EqualTo(2));
        Assert.That(cloneAttribute.Value, Is.EqualTo(5f));
    }

    /// <summary>The untyped assignment used by the configuration cache retains separate runtime elements.</summary>
    [Test]
    public void AssignCopiesConstantWithoutSharingObservers()
    {
        var source = new BasicPowerUp
        {
            Id = Guid.NewGuid(),
            Value = 1.25f,
            AggregateType = AggregateType.Multiplicate,
            MaximumValue = 12f,
        };
        var target = new BasicPowerUp { Value = 20f };
        var sourceNotifications = 0;
        source.ConstantValue.ValueChanged += (_, _) => sourceNotifications++;

        ((IAssignable)target).AssignValuesOf(source, new GameConfiguration());

        Assert.That(target.Id, Is.EqualTo(source.Id));
        Assert.That(target.MaximumValue, Is.EqualTo(12f));
        Assert.That(target.ConstantValue, Is.Not.SameAs(source.ConstantValue));
        Assert.That(target.Value, Is.EqualTo(1.25f));
        Assert.That(target.AggregateType, Is.EqualTo(AggregateType.Multiplicate));

        var targetNotifications = 0;
        target.ConstantValue.ValueChanged += (_, _) => targetNotifications++;
        target.Value = 1.5f;
        source.AggregateType = AggregateType.Maximum;

        Assert.That(sourceNotifications, Is.EqualTo(1));
        Assert.That(targetNotifications, Is.EqualTo(1));
        Assert.That(source.Value, Is.EqualTo(1.25f));
        Assert.That(target.AggregateType, Is.EqualTo(AggregateType.Multiplicate));
    }

    /// <summary>The actual EF model tracks the clone's scalar values, never the shared runtime object.</summary>
    [Test]
    public void EntityFrameworkTracksOnlyTheChangedClone()
    {
        using var context = new TrackingContext();
        var source = new PersistentPowerUp
        {
            Id = Guid.NewGuid(),
            Value = 4f,
            AggregateType = AggregateType.AddFinal,
        };
        var clone = (PersistentPowerUp)source.Clone(new GameConfiguration());
        Assert.That(clone.Id, Is.EqualTo(source.Id));
        clone.Id = Guid.NewGuid();

        var trackedSource = context.Attach(source);
        var trackedClone = context.Attach(clone);
        Assert.That(trackedClone.Metadata.FindNavigation(nameof(PersistentPowerUp.ConstantValue)), Is.Null);
        Assert.That(trackedClone.Metadata.FindProperty(nameof(PersistentPowerUp.ConstantValue)), Is.Null);
        Assert.That(clone.ConstantValue, Is.Not.SameAs(source.ConstantValue));

        clone.Value = 8f;
        clone.AggregateType = AggregateType.Maximum;
        context.ChangeTracker.DetectChanges();

        Assert.That(trackedSource.State, Is.EqualTo(EntityState.Unchanged));
        Assert.That(trackedClone.State, Is.EqualTo(EntityState.Modified));
        Assert.That(trackedClone.Property(value => value.Value).IsModified, Is.True);
        Assert.That(trackedClone.Property(value => value.AggregateType).IsModified, Is.True);
        Assert.That(trackedClone.Property(value => value.Id).IsModified, Is.False);
    }

    private static ComposableAttribute CreateAttribute(SimpleElement value)
    {
        var attribute = new ComposableAttribute(new AttributeDefinition());
        attribute.AddElement(value);
        return attribute;
    }

    private sealed class TrackingContext : EntityDataContext
    {
        protected override void OnConfiguring(DbContextOptionsBuilder optionsBuilder)
            => optionsBuilder.UseNpgsql("Host=never-connect.invalid;Database=unit-test;Timeout=1");
    }
}
