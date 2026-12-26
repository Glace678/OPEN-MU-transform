// <copyright file="ItemStorageOwnershipTrackingTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Model;

/// <summary>
/// Verifies Entity Framework <see cref="ItemStorage"/> collection change tracking preserves ownership
/// when stale removals occur from a non-owning storage.
/// </summary>
[TestFixture]
internal class ItemStorageOwnershipTrackingTests
{
    /// <summary>
    /// Verifies that removing or clearing an item from a non-owning storage does not clear
    /// <see cref="Item.RawItemStorage"/> or <see cref="Item.ItemStorageId"/>.
    /// </summary>
    /// <param name="useClear">If set to <c>true</c>, invokes <c>Clear()</c>; otherwise <c>Remove()</c>.</param>
    [TestCase(false)]
    [TestCase(true)]
    public void StaleRemovalFromNonOwningStoragePreservesOwnership(bool useClear)
    {
        using var database = new EntityDataContext();
        using var context = new PlayerContext(
            database,
            new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null),
            NullLogger<PlayerContext>.Instance);

        var partnerStorage = (ItemStorage)context.CreateNew<MUnique.OpenMU.DataModel.Entities.ItemStorage>();
        var traderStorage = (ItemStorage)context.CreateNew<MUnique.OpenMU.DataModel.Entities.ItemStorage>();
        var item = (Item)context.CreateNew<MUnique.OpenMU.DataModel.Entities.Item>();
        item.ItemSlot = 20;

        partnerStorage.Items.Add(item);
        Assert.That(item.RawItemStorage, Is.SameAs(partnerStorage));
        Assert.That(item.ItemStorageId, Is.EqualTo(partnerStorage.Id));

        // Simulate transfer into traderStorage during settlement, then restoration into partnerStorage
        // before a stale removal/reset fires on traderStorage.
        traderStorage.Items.Add(item);
        Assert.That(item.RawItemStorage, Is.SameAs(traderStorage));
        Assert.That(item.ItemStorageId, Is.EqualTo(traderStorage.Id));

        partnerStorage.Items.Remove(item);
        partnerStorage.Items.Add(item);
        Assert.That(item.RawItemStorage, Is.SameAs(partnerStorage));
        Assert.That(item.ItemStorageId, Is.EqualTo(partnerStorage.Id));

        if (useClear)
        {
            traderStorage.Items.Clear();
        }
        else
        {
            traderStorage.Items.Remove(item);
        }

        Assert.That(item.RawItemStorage, Is.SameAs(partnerStorage));
        Assert.That(item.ItemStorageId, Is.EqualTo(partnerStorage.Id));
    }

    /// <summary>
    /// Verifies that removing an item from its owning storage still clears
    /// <see cref="Item.RawItemStorage"/> and <see cref="Item.ItemStorageId"/>.
    /// </summary>
    [Test]
    public void RemovalFromOwningStorageClearsOwnership()
    {
        using var database = new EntityDataContext();
        using var context = new PlayerContext(
            database,
            new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null),
            NullLogger<PlayerContext>.Instance);

        var storage = (ItemStorage)context.CreateNew<MUnique.OpenMU.DataModel.Entities.ItemStorage>();
        var item = (Item)context.CreateNew<MUnique.OpenMU.DataModel.Entities.Item>();
        item.ItemSlot = 20;

        storage.Items.Add(item);
        Assert.That(item.RawItemStorage, Is.SameAs(storage));
        Assert.That(item.ItemStorageId, Is.EqualTo(storage.Id));

        Assert.That(storage.Items.Remove(item), Is.True);
        Assert.That(item.RawItemStorage, Is.Null);
        Assert.That(item.ItemStorageId, Is.Null);
    }

    /// <summary>
    /// Verifies that clearing both EF storages before restoring normal-slot items preserves
    /// <see cref="Item.RawItemStorage"/> and <see cref="Item.ItemStorageId"/> for both participants.
    /// </summary>
    [Test]
    public void TwoPhaseRollbackPreservesNormalSlotStorageOwnership()
    {
        using var database = new EntityDataContext();
        using var context = new PlayerContext(
            database,
            new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null),
            NullLogger<PlayerContext>.Instance);

        var partnerStorage = (ItemStorage)context.CreateNew<MUnique.OpenMU.DataModel.Entities.ItemStorage>();
        var traderStorage = (ItemStorage)context.CreateNew<MUnique.OpenMU.DataModel.Entities.ItemStorage>();
        var partnerItem = (Item)context.CreateNew<MUnique.OpenMU.DataModel.Entities.Item>();
        var traderItem = (Item)context.CreateNew<MUnique.OpenMU.DataModel.Entities.Item>();
        partnerItem.ItemSlot = 20;
        traderItem.ItemSlot = 21;

        partnerStorage.Items.Add(partnerItem);
        traderStorage.Items.Add(traderItem);

        // Simulate failed settlement where items were moved into the opposite storages.
        partnerStorage.Items.Remove(partnerItem);
        traderStorage.Items.Add(partnerItem);
        traderStorage.Items.Remove(traderItem);
        partnerStorage.Items.Add(traderItem);

        // Two-phase rollback: clear both storages before restoring either backup.
        traderStorage.Items.Clear();
        partnerStorage.Items.Clear();
        partnerStorage.Items.Add(partnerItem);
        traderStorage.Items.Add(traderItem);

        Assert.That(partnerItem.RawItemStorage, Is.SameAs(partnerStorage));
        Assert.That(partnerItem.ItemStorageId, Is.EqualTo(partnerStorage.Id));
        Assert.That(traderItem.RawItemStorage, Is.SameAs(traderStorage));
        Assert.That(traderItem.ItemStorageId, Is.EqualTo(traderStorage.Id));
    }
}
