// <copyright file="CompensationTrackingStateTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Model;

/// <summary>Checks compensation against the real EF model and tracker, without pretending to run SQL.</summary>
[TestFixture]
internal class CompensationTrackingStateTests
{
    /// <summary>GuidV7-valued inputs and their aggregate links must remain pending INSERTs after rollback.</summary>
    [Test]
    public async Task NewAggregateRetainsAddedStateAsync()
    {
        using var database = new EntityDataContext();
        using var context = new PlayerContext(database,
            new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null), NullLogger<PlayerContext>.Instance);
        var item = context.CreateNew<MUnique.OpenMU.DataModel.Entities.Item>();
        var link = context.CreateNew<MUnique.OpenMU.DataModel.Entities.ItemOptionLink>();
        item.ItemOptions.Add(link);
        Assert.That(((Item)item).Id, Is.Not.EqualTo(Guid.Empty));
        Assert.That(database.Entry(item).State, Is.EqualTo(EntityState.Added));
        var restore = context.CaptureTrackingState(item);
        Assert.That(await context.DeleteAsync(item).ConfigureAwait(false), Is.True);
        Assert.That(database.Entry(item).State, Is.EqualTo(EntityState.Detached));
        restore();
        Assert.That(database.Entry(item).State, Is.EqualTo(EntityState.Added));
        Assert.That(database.Entry(link).State, Is.EqualTo(EntityState.Added));
    }

    /// <summary>Existing rows are restored without turning them into duplicate INSERTs.</summary>
    [TestCase(false)]
    [TestCase(true)]
    public async Task ExistingAggregateRetainsStateAsync(bool modified)
    {
        using var database = new EntityDataContext();
        using var context = new PlayerContext(database,
            new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null), NullLogger<PlayerContext>.Instance);
        var item = context.CreateNew<MUnique.OpenMU.DataModel.Entities.Item>();
        database.ChangeTracker.AcceptAllChanges(); // Tracker-only existing-row precondition; no SQL is claimed.
        if (modified)
        {
            item.Durability = 7;
            database.Entry(item).Property(nameof(item.Durability)).IsModified = true;
        }

        var expected = database.Entry(item).State;
        var restore = context.CaptureTrackingState(item);
        await context.DeleteAsync(item).ConfigureAwait(false);
        restore();
        Assert.That(database.Entry(item).State, Is.EqualTo(expected));
        if (modified)
        {
            Assert.That(database.Entry(item).Properties.Where(property => property.IsModified)
                .Select(property => property.Metadata.Name), Is.EquivalentTo(new[] { nameof(item.Durability) }));
        }
    }
}
