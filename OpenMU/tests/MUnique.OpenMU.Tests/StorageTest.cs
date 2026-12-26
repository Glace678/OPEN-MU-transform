// <copyright file="StorageTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Moq;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;

/// <summary>
/// Tests the <see cref="Storage"/>.
/// </summary>
[TestFixture]
public class StorageTest
{
    /// <summary>
    /// Tests the adding of a small item to the upper left corner of the storage.
    /// </summary>
    [Test]
    public async ValueTask AddItem1X1TopLeftAsync()
    {
        var itemStorage = this.CreateItemStorage();
        var storage = new Storage(12 + 64, 12, 0, itemStorage) as IStorage;
        var item = this.GetItem(1, 1);
        var added = await storage.AddItemAsync(12, item).ConfigureAwait(false);
        Assert.That(added, Is.True);
        Assert.That(storage.Items.Contains(item), Is.True);
        Assert.That(storage.FreeSlots.Contains((byte)12), Is.False);
    }

    /// <summary>
    /// Tests adding a 2x2 item to the right bottom corner of the storage.
    /// </summary>
    [Test]
    public async ValueTask AddItem2X2AtRightBottomAsync()
    {
        var itemStorage = this.CreateItemStorage();
        var storage = new Storage(12 + 64, 12, 0, itemStorage) as IStorage;
        var item = this.GetItem(2, 2);
        byte slot = 12 + (6 * 8) + 6;
        var added = await storage.AddItemAsync(slot, item).ConfigureAwait(false);
        Assert.That(added, Is.True);
        Assert.That(storage.Items.Contains(item), Is.True);
        Assert.That(storage.FreeSlots.Contains(slot), Is.False);
    }

    /// <summary>
    /// Tests if the adding of the item fails because the same slot is already in use by another item.
    /// </summary>
    [Test]
    public async ValueTask AddItemFailSpaceInUseAsync()
    {
        var itemStorage = this.CreateItemStorage();
        var storage = new Storage(12 + 64, 12, 0, itemStorage) as IStorage;
        await storage.AddItemAsync(12, this.GetItem(1, 1)).ConfigureAwait(false);
        var item = this.GetItem(1, 1);
        var added = await storage.AddItemAsync(12, item).ConfigureAwait(false);
        Assert.That(added, Is.False);
        Assert.That(storage.Items.Contains(item), Is.False);
        Assert.That(storage.FreeSlots.Contains((byte)12), Is.False);
    }

    /// <summary>
    /// Tests if the adding of the item one line below another 2x2 item fails.
    /// </summary>
    [Test]
    public async ValueTask AddItemFailSpaceInUseVerticalAsync()
    {
        var itemStorage = this.CreateItemStorage();
        var storage = new Storage(12 + 64, 12, 0, itemStorage) as IStorage;
        var addedItem = this.GetItem(2, 2);
        await storage.AddItemAsync(12, addedItem).ConfigureAwait(false);
        var added = await storage.AddItemAsync(13, this.GetItem(1, 1)).ConfigureAwait(false);
        Assert.That(added, Is.False);
        added = await storage.AddItemAsync(12 + 8, this.GetItem(1, 1)).ConfigureAwait(false);
        Assert.That(added, Is.False);
        Assert.That(storage.Items.Count(), Is.EqualTo(1));
        Assert.That(storage.Items.Contains(addedItem), Is.True);
        Assert.That(storage.FreeSlots.Contains((byte)12), Is.False);
        Assert.That(storage.FreeSlots.Contains((byte)13), Is.False);
        Assert.That(storage.FreeSlots.Contains((byte)(12 + 8)), Is.False);
        Assert.That(storage.FreeSlots.Contains((byte)(13 + 8)), Is.False);
    }

    /// <summary>
    /// Tests if adding an 2x1 item at the right border fails,
    /// because the left part of the item would hang over.
    /// </summary>
    [Test]
    public async ValueTask AddItem2X1FailRightBorderAsync()
    {
        var itemStorage = this.CreateItemStorage();
        var storage = new Storage(12 + 64, 12, 0, itemStorage) as IStorage;
        var added = await storage.AddItemAsync(12 + 7, this.GetItem(2, 1)).ConfigureAwait(false);
        Assert.That(added, Is.False);
        Assert.That(storage.FreeSlots.Contains((byte)(12 + 7)), Is.True);
    }

    /// <summary>
    /// Tests if adding an 1x2 item at the bottom border fails,
    /// because the bottom part of the item would hang over.
    /// </summary>
    [Test]
    public async ValueTask AddItem1X2FailBottomAsync()
    {
        var itemStorage = this.CreateItemStorage();
        var storage = new Storage(12 + 64, 12, 0, itemStorage) as IStorage;
        var added = await storage.AddItemAsync(12 + (7 * 8), this.GetItem(1, 2)).ConfigureAwait(false);
        Assert.That(added, Is.False);
        Assert.That(storage.FreeSlots.Contains((byte)(12 + (7 * 8))), Is.True);
    }

    /// <summary>
    /// Tests that adding a <see cref="TemporaryItem"/> via single-argument <see cref="IStorage.AddItemAsync(Item)"/>
    /// into <see cref="InventoryStorage"/> persists it into a primary inventory slot.
    /// </summary>
    [Test]
    public async ValueTask InventoryStorageAddTemporaryItemPrimarySlotPersistsAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var temporaryItem = this.CreateTemporaryItem(1, 1);

        var added = await player.Inventory!.AddItemAsync(temporaryItem).ConfigureAwait(false);

        Assert.That(added, Is.True);
        var storedItem = player.Inventory.Items.Single();
        Assert.That(storedItem, Is.Not.InstanceOf<TemporaryItem>());
        Assert.That(storedItem, Is.Not.SameAs(temporaryItem));
        Assert.That(storedItem.Definition, Is.SameAs(temporaryItem.Definition));
        Assert.That(storedItem.ItemSlot, Is.InRange(
            InventoryConstants.EquippableSlotsCount,
            InventoryConstants.GetInventorySize(0) - 1));
        Assert.That(player.SelectedCharacter!.Inventory!.Items.Single(), Is.SameAs(storedItem));
    }

    /// <summary>
    /// Tests that adding a <see cref="TemporaryItem"/> via single-argument <see cref="IStorage.AddItemAsync(Item)"/>
    /// into <see cref="InventoryStorage"/> persists it when placed into an inventory extension slot.
    /// </summary>
    [Test]
    public async ValueTask InventoryStorageAddTemporaryItemExtensionSlotPersistsAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.SelectedCharacter!.InventoryExtensions = 1;
        var inventory = new InventoryStorage(player, player.GameContext);
        var fillerCount = InventoryConstants.InventoryRows * InventoryConstants.RowSize;
        for (var i = 0; i < fillerCount; i++)
        {
            var fillerSlot = (byte)(InventoryConstants.EquippableSlotsCount + i);
            Assert.That(await inventory.AddItemAsync(fillerSlot, this.GetItem(1, 1)).ConfigureAwait(false), Is.True);
        }

        var temporaryItem = this.CreateTemporaryItem(1, 1);
        var added = await inventory.AddItemAsync(temporaryItem).ConfigureAwait(false);

        Assert.That(added, Is.True);
        var storedItem = inventory.GetItem(InventoryConstants.FirstExtensionItemSlotIndex);
        Assert.That(storedItem, Is.Not.Null);
        Assert.That(storedItem, Is.Not.InstanceOf<TemporaryItem>());
        Assert.That(storedItem, Is.Not.SameAs(temporaryItem));
        Assert.That(storedItem!.Definition, Is.SameAs(temporaryItem.Definition));
        Assert.That(storedItem.ItemSlot, Is.GreaterThanOrEqualTo(InventoryConstants.FirstExtensionItemSlotIndex));
        Assert.That(player.SelectedCharacter.Inventory!.Items, Does.Contain(storedItem));
    }

    /// <summary>
    /// Tests that single-argument <see cref="IStorage.AddItemAsync(Item)"/> on <see cref="ShopStorage"/>
    /// rejects additions while <see cref="ShopStorage.StoreOpen"/> is true and succeeds when closed.
    /// </summary>
    [Test]
    public async ValueTask ShopStorageAddItemSingleArgRespectsStoreOpenAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var shopStorage = player.ShopStorage!;
        var item = this.GetItem(1, 1);

        shopStorage.StoreOpen = true;
        var addedWhileOpen = await shopStorage.AddItemAsync(item).ConfigureAwait(false);
        Assert.That(addedWhileOpen, Is.False);
        Assert.That(shopStorage.Items, Is.Empty);

        shopStorage.StoreOpen = false;
        var addedWhileClosed = await shopStorage.AddItemAsync(item).ConfigureAwait(false);
        Assert.That(addedWhileClosed, Is.True);
        Assert.That(shopStorage.Items, Does.Contain(item));
    }

    private TemporaryItem CreateTemporaryItem(byte width, byte height)
    {
        var definition = this.GetItemDefintion(width, height);
        return new TemporaryItem
        {
            Definition = definition,
            Durability = definition.Durability,
        };
    }

    private ItemDefinition GetItemDefintion(byte width, byte heigth)
    {
        var itemDefinition = new ItemDefinition
        {
            Durability = 100,
            Width = width,
            Height = heigth,
        };
        return itemDefinition;
    }

    private Item GetItem(byte width, byte heigth)
    {
        var item = new Item { Definition = this.GetItemDefintion(width, heigth) };
        item.Durability = item.Definition.Durability;
        return item;
    }

    private ItemStorage CreateItemStorage()
    {
        var storage = new Mock<ItemStorage>();
        storage.Setup(s => s.Items).Returns(new List<Item>());
        return storage.Object;
    }
}