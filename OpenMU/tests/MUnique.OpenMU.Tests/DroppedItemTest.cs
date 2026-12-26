// <copyright file="DroppedItemTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;
using NUnit.Framework;

/// <summary>
/// Regression tests for <see cref="DroppedItem"/> pickup boundaries, rollback, and disposal state.
/// </summary>
[TestFixture]
public class DroppedItemTest
{
    /// <summary>
    /// Verifies that <see cref="DroppedItem.TryPickUpByAsync"/> rejects equippable slot 11
    /// (<see cref="InventoryConstants.LastEquippableItemSlotIndex"/>) while allowing normal inventory slots.
    /// </summary>
    [Test]
    public async Task TryPickUpByAsyncRejectsLastEquippableSlot11Async()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var otherPlayer = await PlayerTestHelper.CreatePlayerAsync(player.GameContext).ConfigureAwait(false);

        var inventoryMock = new Mock<IInventoryStorage>();
        inventoryMock.Setup(i => i.CheckInvSpace(It.IsAny<Item>()))
            .Returns(InventoryConstants.LastEquippableItemSlotIndex);
        ReplaceInventory(player, inventoryMock.Object);

        var item = CreateNonStackableItem();
        await using var droppedItem = new DroppedItem(item, new Point(100, 100), player.CurrentMap!, null, null);

        var (success, stackTarget) = await droppedItem.TryPickUpByAsync(player).ConfigureAwait(false);

        Assert.That(success, Is.False);
        Assert.That(stackTarget, Is.Null);
        inventoryMock.Verify(i => i.AddItemAsync(It.IsAny<byte>(), It.IsAny<Item>()), Times.Never);

        var (otherSuccess, _) = await droppedItem.TryPickUpByAsync(otherPlayer).ConfigureAwait(false);
        Assert.That(otherSuccess, Is.True);
        Assert.That(item.ItemSlot, Is.GreaterThanOrEqualTo(InventoryConstants.EquippableSlotsCount));
    }

    /// <summary>
    /// Verifies that an exception from <see cref="IStorage.AddItemAsync(byte, Item)"/> detaches
    /// a persistent item and restores pickup availability so another player can pick it up.
    /// </summary>
    [Test]
    public async Task TryPickUpByAsyncWhenAddItemThrowsRollsBackAndDetachesPersistentItemAsync()
    {
        var failingContextMock = new Mock<IPlayerContext>();
        var provider = CreateProviderWithFirstPlayerContext(failingContextMock.Object);

        var failingPlayer = await PlayerTestHelper.CreatePlayerWithProviderAsync(provider).ConfigureAwait(false);
        var otherPlayer = await PlayerTestHelper.CreatePlayerAsync(failingPlayer.GameContext).ConfigureAwait(false);

        var throwingInventory = CreateThrowingInventory(InventoryConstants.EquippableSlotsCount);
        ReplaceInventory(failingPlayer, throwingInventory.Object);

        var item = CreateNonStackableItem();
        await using var droppedItem = new DroppedItem(item, new Point(100, 100), failingPlayer.CurrentMap!, null, null);

        Assert.ThrowsAsync<InvalidOperationException>(async () =>
            await droppedItem.TryPickUpByAsync(failingPlayer).ConfigureAwait(false));

        failingContextMock.Verify(c => c.Attach(item), Times.Once);
        failingContextMock.Verify(c => c.Detach(item), Times.Once);

        var (otherSuccess, _) = await droppedItem.TryPickUpByAsync(otherPlayer).ConfigureAwait(false);
        Assert.That(otherSuccess, Is.True);
        Assert.That(otherPlayer.Inventory!.Items, Does.Contain(item));
    }

    /// <summary>
    /// Verifies that an exception from <see cref="IStorage.AddItemAsync(byte, Item)"/> for a
    /// <see cref="TemporaryItem"/> rolls back availability without calling <see cref="IContext.Detach"/>,
    /// allowing the item to expire cleanly.
    /// </summary>
    [Test]
    public async Task TryPickUpByAsyncWhenAddItemThrowsForTemporaryItemDoesNotDetachAndAllowsExpiryAsync()
    {
        var failingContextMock = new Mock<IPlayerContext>();
        var provider = CreateProviderWithFirstPlayerContext(failingContextMock.Object);

        var failingPlayer = await PlayerTestHelper.CreatePlayerWithProviderAsync(provider).ConfigureAwait(false);
        var shortExpiryMap = new GameMap(
            failingPlayer.CurrentMap!.Definition,
            TimeSpan.FromMilliseconds(150),
            8);

        var throwingInventory = CreateThrowingInventory(InventoryConstants.EquippableSlotsCount);
        ReplaceInventory(failingPlayer, throwingInventory.Object);

        var temporaryItem = new TemporaryItem
        {
            Definition = CreateNonStackableItemDefinition(),
            Durability = 1,
        };
        await using var droppedItem = new DroppedItem(
            temporaryItem,
            new Point(100, 100),
            shortExpiryMap,
            null,
            null);

        Assert.ThrowsAsync<InvalidOperationException>(async () =>
            await droppedItem.TryPickUpByAsync(failingPlayer).ConfigureAwait(false));

        failingContextMock.Verify(c => c.Attach(It.IsAny<object>()), Times.Never);
        failingContextMock.Verify(c => c.Detach(It.IsAny<object>()), Times.Never);

        var deadline = DateTime.UtcNow.AddSeconds(5);
        while (!droppedItem.IsDisposed && DateTime.UtcNow < deadline)
        {
            await Task.Delay(25).ConfigureAwait(false);
        }

        Assert.That(droppedItem.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that <see cref="DroppedItem.IsPlayerAnOwner"/> returns <c>false</c> for strangers
    /// (and former owners) after <see cref="AsyncDisposable.DisposeAsync"/> is called.
    /// </summary>
    [Test]
    public async Task IsPlayerAnOwnerAfterDisposeAsyncReturnsFalseForStrangerAsync()
    {
        var owner = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var stranger = await PlayerTestHelper.CreatePlayerAsync(owner.GameContext).ConfigureAwait(false);

        var ownedDrop = new DroppedItem(
            CreateNonStackableItem(),
            new Point(100, 100),
            owner.CurrentMap!,
            owner,
            new[] { owner });

        Assert.That(ownedDrop.IsPlayerAnOwner(owner), Is.True);
        Assert.That(ownedDrop.IsPlayerAnOwner(stranger), Is.False);

        await ownedDrop.DisposeAsync().ConfigureAwait(false);

        Assert.That(ownedDrop.IsPlayerAnOwner(stranger), Is.False);
        Assert.That(ownedDrop.IsPlayerAnOwner(owner), Is.False);

        var unownedDrop = new DroppedItem(
            CreateNonStackableItem(),
            new Point(100, 100),
            owner.CurrentMap!,
            owner,
            null);

        Assert.That(unownedDrop.IsPlayerAnOwner(stranger), Is.True);

        await unownedDrop.DisposeAsync().ConfigureAwait(false);

        Assert.That(unownedDrop.IsPlayerAnOwner(stranger), Is.False);
    }

    /// <summary>
    /// Verifies that a directly disposed unowned <see cref="DroppedItem"/> rejects subsequent pickup attempts.
    /// </summary>
    [Test]
    public async Task TryPickUpByAsyncAfterDirectDisposeReturnsFalseAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var droppedItem = new DroppedItem(
            CreateNonStackableItem(),
            new Point(100, 100),
            player.CurrentMap!,
            null,
            null);

        await droppedItem.DisposeAsync().ConfigureAwait(false);

        var (success, stackTarget) = await droppedItem.TryPickUpByAsync(player).ConfigureAwait(false);

        Assert.That(success, Is.False);
        Assert.That(stackTarget, Is.Null);
        Assert.That(player.Inventory!.Items, Is.Empty);
    }

    /// <summary>
    /// Verifies that concurrent stack pickup and direct <see cref="AsyncDisposable.DisposeAsync"/>
    /// on a persisted stackable drop never increment stack durability without deleting the persisted item.
    /// </summary>
    [Test]
    public async Task ConcurrentStackAndDirectDisposeNeverDuplicatesPersistedItemAsync()
    {
        var stackDef = new ItemDefinition
        {
            Group = 14,
            Number = 1,
            Width = 1,
            Height = 1,
            Durability = 20,
        };

        for (var iteration = 0; iteration < 30; iteration++)
        {
            var deletedCount = 0;
            var innerProvider = new InMemoryPersistenceContextProvider();
            var tradeContextMock = new Mock<IContext>();
            tradeContextMock.Setup(c => c.DeleteAsync(It.IsAny<Item>()))
                .Callback(() => Interlocked.Increment(ref deletedCount))
                .ReturnsAsync(true);
            tradeContextMock.Setup(c => c.SaveChangesAsync(It.IsAny<CancellationToken>()))
                .ReturnsAsync(true);

            var providerMock = new Mock<IPersistenceContextProvider>();
            providerMock.Setup(p => p.CreateNewPlayerContext(It.IsAny<GameConfiguration>()))
                .Returns((GameConfiguration config) => innerProvider.CreateNewPlayerContext(config));
            providerMock.Setup(p => p.CreateNewContext()).Returns(() => innerProvider.CreateNewContext());
            providerMock.Setup(p => p.CreateNewContext(It.IsAny<GameConfiguration>()))
                .Returns((GameConfiguration config) => innerProvider.CreateNewContext(config));
            providerMock.Setup(p => p.CreateNewTradeContext()).Returns(() => tradeContextMock.Object);

            var player = await PlayerTestHelper.CreatePlayerWithProviderAsync(providerMock.Object)
                .ConfigureAwait(false);
            var existingStack = new Item { Definition = stackDef, Durability = 2 };
            Assert.That(await player.Inventory!.AddItemAsync(20, existingStack).ConfigureAwait(false), Is.True);

            var droppedStack = new Item { Definition = stackDef, Durability = 3 };
            var droppedItem = new DroppedItem(
                droppedStack,
                new Point(100, 100),
                player.CurrentMap!,
                player,
                null,
                wasItemPersisted: true);

            var gate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var pickUpTask = Task.Run(async () =>
            {
                await gate.Task.ConfigureAwait(false);
                return await droppedItem.TryPickUpByAsync(player).ConfigureAwait(false);
            });
            var disposeTask = Task.Run(async () =>
            {
                await gate.Task.ConfigureAwait(false);
                await droppedItem.DisposeAsync().ConfigureAwait(false);
            });

            gate.SetResult();
            await Task.WhenAll(pickUpTask, disposeTask).ConfigureAwait(false);

            var (pickedUp, _) = await pickUpTask.ConfigureAwait(false);
            if (pickedUp)
            {
                Assert.That(existingStack.Durability, Is.EqualTo(5));
                Assert.That(deletedCount, Is.EqualTo(1));
            }
            else
            {
                Assert.That(existingStack.Durability, Is.EqualTo(2));
                Assert.That(deletedCount, Is.EqualTo(0));
            }
        }
    }

    private static ItemDefinition CreateNonStackableItemDefinition() => new()
    {
        Group = 0,
        Number = 1,
        Width = 1,
        Height = 1,
        Durability = 1,
    };

    private static Item CreateNonStackableItem() => new()
    {
        Definition = CreateNonStackableItemDefinition(),
        Durability = 1,
    };

    private static Mock<IInventoryStorage> CreateThrowingInventory(byte slot)
    {
        var inventoryMock = new Mock<IInventoryStorage>();
        inventoryMock.Setup(i => i.CheckInvSpace(It.IsAny<Item>())).Returns(slot);
        inventoryMock.Setup(i => i.AddItemAsync(slot, It.IsAny<Item>()))
            .ThrowsAsync(new InvalidOperationException("Simulated inventory failure"));
        return inventoryMock;
    }

    private static IPersistenceContextProvider CreateProviderWithFirstPlayerContext(IPlayerContext firstContext)
    {
        var innerProvider = new InMemoryPersistenceContextProvider();
        var providerMock = new Mock<IPersistenceContextProvider>();
        var returnedFirst = false;

        providerMock.Setup(p => p.CreateNewPlayerContext(It.IsAny<GameConfiguration>()))
            .Returns((GameConfiguration config) =>
            {
                if (!returnedFirst)
                {
                    returnedFirst = true;
                    return firstContext;
                }

                return innerProvider.CreateNewPlayerContext(config);
            });
        providerMock.Setup(p => p.CreateNewContext())
            .Returns(() => innerProvider.CreateNewContext());
        providerMock.Setup(p => p.CreateNewContext(It.IsAny<GameConfiguration>()))
            .Returns((GameConfiguration config) => innerProvider.CreateNewContext(config));
        providerMock.Setup(p => p.CreateNewTradeContext())
            .Returns(() => innerProvider.CreateNewTradeContext());

        return providerMock.Object;
    }

    private static void ReplaceInventory(Player player, IInventoryStorage inventory)
    {
        var storagesField = typeof(Player).GetField("_storages", BindingFlags.Instance | BindingFlags.NonPublic)!;
        var storages = storagesField.GetValue(player)!;
        var inventoryProperty = storages.GetType().GetProperty(
            nameof(PlayerStorages.Inventory),
            BindingFlags.Instance | BindingFlags.Public)!;
        inventoryProperty.SetValue(storages, inventory);
    }
}
