// <copyright file="NpcShopRepairRegressionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Economy;

using System.Reflection;
using Moq;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Inventory;

/// <summary>
/// Regression tests for NPC buy, sell, and repair serialization and in-place rollback.
/// </summary>
[TestFixture]
public class NpcShopRepairRegressionTests
{
    /// <summary>
    /// Failed placement during NPC buy deletes the newly created item and leaves Zen and notifications untouched.
    /// </summary>
    /// <param name="throws">Whether placement throws instead of returning <c>false</c>.</param>
    [TestCase(false)]
    [TestCase(true)]
    public async Task BuyPlacementFailureLeavesZenAndContextCleanAsync(bool throws)
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        var storeItem = SetupMerchant(player, value: 300);
        player.Money = 1_000_000;
        Mock.Get(player.ViewPlugIns.GetPlugIn<IUpdateMoneyPlugIn>()!).Invocations.Clear();

        var twoArgCalled = false;
        var oneArgCalled = false;
        WrapInventory(player, (inner, method, args) =>
        {
            if (method.Name == nameof(IStorage.AddItemAsync))
            {
                if (args?.Length == 2)
                {
                    twoArgCalled = true;
                    return throws
                        ? throw new InvalidOperationException("Injected placement failure.")
                        : ValueTask.FromResult(false);
                }

                oneArgCalled = true;
            }

            return EconomyProxy.Forward(inner, method, args);
        });

        await new BuyNpcItemAction().BuyItemAsync(player, storeItem.ItemSlot).ConfigureAwait(false);

        Assert.That(twoArgCalled, Is.True, "BuyNpcItemAction should use two-argument AddItemAsync(byte, Item).");
        Assert.That(oneArgCalled, Is.False, "BuyNpcItemAction should not call one-argument AddItemAsync(Item).");
        Assert.That(player.Money, Is.EqualTo(1_000_000));
        Assert.That(player.Inventory!.Items, Is.Empty);
        Assert.That(fixture.Players[0].Attached.OfType<Item>(), Is.Empty);
        Mock.Get(player.ViewPlugIns.GetPlugIn<IBuyNpcItemFailedPlugIn>()!)
            .Verify(p => p.BuyNpcItemFailedAsync(), Times.Once);
        Mock.Get(player.ViewPlugIns.GetPlugIn<INpcItemBoughtPlugIn>()!)
            .Verify(p => p.NpcItemBoughtAsync(It.IsAny<Item>()), Times.Never);
        Mock.Get(player.ViewPlugIns.GetPlugIn<IUpdateMoneyPlugIn>()!)
            .Verify(p => p.UpdateMoneyAsync(), Times.Never);
    }

    /// <summary>
    /// Payment failure after inventory placement removes the item from inventory and deletes it from persistence.
    /// </summary>
    [Test]
    public async Task BuyPaymentFailureAfterPlacementRemovesAndDeletesItemAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        var storeItem = SetupMerchant(player, value: 500);
        player.Money = 0;
        Mock.Get(player.ViewPlugIns.GetPlugIn<IUpdateMoneyPlugIn>()!).Invocations.Clear();

        await new BuyNpcItemAction().BuyItemAsync(player, storeItem.ItemSlot).ConfigureAwait(false);

        Assert.That(player.Money, Is.Zero);
        Assert.That(player.Inventory!.Items, Is.Empty);
        Assert.That(fixture.Players[0].Attached.OfType<Item>(), Is.Empty);
        Mock.Get(player.ViewPlugIns.GetPlugIn<IBuyNpcItemFailedPlugIn>()!)
            .Verify(p => p.BuyNpcItemFailedAsync(), Times.Once);
        Mock.Get(player.ViewPlugIns.GetPlugIn<INpcItemBoughtPlugIn>()!)
            .Verify(p => p.NpcItemBoughtAsync(It.IsAny<Item>()), Times.Never);
        Mock.Get(player.ViewPlugIns.GetPlugIn<IUpdateMoneyPlugIn>()!)
            .Verify(p => p.UpdateMoneyAsync(), Times.Never);
    }

    /// <summary>
    /// Successful NPC buy places the item at the validated target slot via two-argument AddItemAsync.
    /// </summary>
    [Test]
    public async Task BuyHonorsValidatedTargetSlotAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        var storeItem = SetupMerchant(player, value: 120);
        player.Money = 1_000_000;
        Mock.Get(player.ViewPlugIns.GetPlugIn<IUpdateMoneyPlugIn>()!).Invocations.Clear();
        var expectedSlot = player.Inventory!.CheckInvSpace(storeItem);
        Assert.That(expectedSlot, Is.Not.Null);

        byte? observedSlot = null;
        var oneArgCalled = false;
        WrapInventory(player, (inner, method, args) =>
        {
            if (method.Name == nameof(IStorage.AddItemAsync))
            {
                if (args?.Length == 2)
                {
                    observedSlot = (byte)args[0]!;
                }
                else
                {
                    oneArgCalled = true;
                }
            }

            return EconomyProxy.Forward(inner, method, args);
        });

        await new BuyNpcItemAction().BuyItemAsync(player, storeItem.ItemSlot).ConfigureAwait(false);

        Assert.That(oneArgCalled, Is.False);
        Assert.That(observedSlot, Is.EqualTo(expectedSlot));
        Assert.That(player.Inventory.GetItem(expectedSlot!.Value), Is.Not.Null);
        Assert.That(player.Money, Is.LessThan(1_000_000));
        Mock.Get(player.ViewPlugIns.GetPlugIn<INpcItemBoughtPlugIn>()!)
            .Verify(p => p.NpcItemBoughtAsync(It.IsAny<Item>()), Times.Once);
        Mock.Get(player.ViewPlugIns.GetPlugIn<IUpdateMoneyPlugIn>()!)
            .Verify(p => p.UpdateMoneyAsync(), Times.AtLeastOnce);
    }

    /// <summary>
    /// If removing the sold item fails to clear its slot, Zen is not credited and the item remains intact.
    /// </summary>
    [Test]
    public async Task SellRemovalFailureKeepsItemAndCreditsZeroZenAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        SetupMerchant(player, value: 300);
        var item = CreateSellableItem(player, value: 600);
        const byte originalSlot = 20;
        Assert.That(await player.Inventory!.AddItemAsync(originalSlot, item).ConfigureAwait(false), Is.True);
        player.Money = 100;

        WrapInventory(player, (inner, method, args) =>
            method.Name == nameof(IStorage.RemoveItemAsync)
                ? ValueTask.CompletedTask
                : EconomyProxy.Forward(inner, method, args));

        var sold = await new SellItemToNpcAction().SellItemAsync(player, originalSlot).ConfigureAwait(false);

        Assert.That(sold, Is.False);
        Assert.That(player.Money, Is.EqualTo(100));
        Assert.That(player.Inventory.GetItem(originalSlot), Is.SameAs(item));
        Assert.That(fixture.Players[0].Attached, Does.Contain(item));
        Mock.Get(player.ViewPlugIns.GetPlugIn<IItemSoldToNpcPlugIn>()!)
            .Verify(p => p.ItemSoldToNpcAsync(false), Times.Once);
        Mock.Get(player.ViewPlugIns.GetPlugIn<IItemSoldToNpcPlugIn>()!)
            .Verify(p => p.ItemSoldToNpcAsync(true), Times.Never);
    }

    /// <summary>
    /// If DeleteAsync fails or throws during NPC sale, the item is restored to its original slot and no Zen is added.
    /// </summary>
    /// <param name="throws">Whether DeleteAsync throws instead of returning <c>false</c>.</param>
    [TestCase(false)]
    [TestCase(true)]
    public async Task SellDeleteFailureRestoresItemAndCreditsZeroZenAsync(bool throws)
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        SetupMerchant(player, value: 300);
        var item = CreateSellableItem(player, value: 600);
        const byte originalSlot = 24;
        Assert.That(await player.Inventory!.AddItemAsync(originalSlot, item).ConfigureAwait(false), Is.True);
        player.Money = 50;
        fixture.Players[0].FailDelete = !throws;
        fixture.Players[0].ThrowOnDelete = throws;

        var sold = await new SellItemToNpcAction().SellItemAsync(player, originalSlot).ConfigureAwait(false);

        Assert.That(sold, Is.False);
        Assert.That(player.Money, Is.EqualTo(50));
        Assert.That(player.Inventory.GetItem(originalSlot), Is.SameAs(item));
        Assert.That(item.ItemSlot, Is.EqualTo(originalSlot));
        Assert.That(fixture.Players[0].Attached, Does.Contain(item));
        Assert.That(player.IsEconomyPersistencePending, Is.False);
        Mock.Get(player.ViewPlugIns.GetPlugIn<IItemSoldToNpcPlugIn>()!)
            .Verify(p => p.ItemSoldToNpcAsync(false), Times.Once);
    }

    /// <summary>
    /// If TryAddMoney fails at the inventory money cap, the item is restored to its original slot and Zen stays capped.
    /// </summary>
    [Test]
    public async Task SellMaxMoneyFailureRestoresItemAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        SetupMerchant(player, value: 300);
        var item = CreateSellableItem(player, value: 600);
        const byte originalSlot = 26;
        Assert.That(await player.Inventory!.AddItemAsync(originalSlot, item).ConfigureAwait(false), Is.True);
        player.Money = int.MaxValue;

        var sold = await new SellItemToNpcAction().SellItemAsync(player, originalSlot).ConfigureAwait(false);

        Assert.That(sold, Is.False);
        Assert.That(player.Money, Is.EqualTo(int.MaxValue));
        Assert.That(player.Inventory.GetItem(originalSlot), Is.SameAs(item));
        Assert.That(fixture.Players[0].Attached, Does.Contain(item));
        Mock.Get(player.ViewPlugIns.GetPlugIn<IItemSoldToNpcPlugIn>()!)
            .Verify(p => p.ItemSoldToNpcAsync(false), Times.Once);
    }

    /// <summary>
    /// If sale rollback itself cannot re-insert the item, IsEconomyPersistencePending is flagged.
    /// </summary>
    [Test]
    public async Task SellCompensationFailureFlagsPersistencePendingAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        SetupMerchant(player, value: 300);
        var item = CreateSellableItem(player, value: 600);
        const byte originalSlot = 28;
        Assert.That(await player.Inventory!.AddItemAsync(originalSlot, item).ConfigureAwait(false), Is.True);
        player.Money = 25;
        fixture.Players[0].FailDelete = true;

        WrapInventory(player, (inner, method, args) =>
            method.Name == nameof(IStorage.AddItemAsync) && args?.Length == 2
                ? ValueTask.FromResult(false)
                : EconomyProxy.Forward(inner, method, args));

        var sold = await new SellItemToNpcAction().SellItemAsync(player, originalSlot).ConfigureAwait(false);

        Assert.That(sold, Is.False);
        Assert.That(player.Money, Is.EqualTo(25));
        Assert.That(player.IsEconomyPersistencePending, Is.True);
        Mock.Get(player.ViewPlugIns.GetPlugIn<IItemSoldToNpcPlugIn>()!)
            .Verify(p => p.ItemSoldToNpcAsync(false), Times.Once);
    }

    /// <summary>
    /// PeriodicSaveProgressPlugIn queues cleanly behind NPC buy, sell, single repair, and repair-all actions.
    /// </summary>
    /// <param name="actionName">The NPC economy action to serialize against periodic save.</param>
    [TestCase("buy")]
    [TestCase("sell")]
    [TestCase("repair-one")]
    [TestCase("repair-all")]
    public async Task PeriodicSaveQueuesBehindNpcActionAsync(string actionName)
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        var context = (GameContext)player.GameContext;
        await context.AddPlayerAsync(player).ConfigureAwait(false);
        var storeItem = SetupMerchant(player, value: 300);
        player.Money = 1_000_000;

        var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var actionTask = StartBlockedNpcAction(player, storeItem, actionName, entered, release);

        await entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var saveTask = new PeriodicSaveProgressPlugIn().ExecuteTaskAsync(context).AsTask();
        Assert.That(saveTask.IsCompleted, Is.False, $"Periodic save should queue behind {actionName}.");

        release.SetResult();
        await Task.WhenAll(actionTask, saveTask).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(fixture.Players[0].Overlaps, Is.Zero);
    }

    private static Task StartBlockedNpcAction(
        Player player,
        Item storeItem,
        string actionName,
        TaskCompletionSource entered,
        TaskCompletionSource release)
    {
        if (actionName == "buy")
        {
            Mock.Get(player.ViewPlugIns.GetPlugIn<INpcItemBoughtPlugIn>()!)
                .Setup(p => p.NpcItemBoughtAsync(It.IsAny<Item>()))
                .Returns(async () =>
                {
                    entered.TrySetResult();
                    await release.Task.ConfigureAwait(false);
                });
            return new BuyNpcItemAction().BuyItemAsync(player, storeItem.ItemSlot).AsTask();
        }

        if (actionName == "sell")
        {
            var sellItem = CreateSellableItem(player, value: 600);
            Assert.That(player.Inventory!.AddItemAsync(20, sellItem).AsTask().GetAwaiter().GetResult(), Is.True);
            Mock.Get(player.ViewPlugIns.GetPlugIn<IItemSoldToNpcPlugIn>()!)
                .Setup(p => p.ItemSoldToNpcAsync(true))
                .Returns(async () =>
                {
                    entered.TrySetResult();
                    await release.Task.ConfigureAwait(false);
                });
            return new SellItemToNpcAction().SellItemAsync(player, 20).AsTask();
        }

        var wornItem = CreateRepairableItem(player, value: 600);
        var equipSlot = InventoryConstants.FirstEquippableItemSlotIndex;
        Assert.That(player.Inventory!.AddItemAsync(equipSlot, wornItem).AsTask().GetAwaiter().GetResult(), Is.True);
        Mock.Get(player.ViewPlugIns.GetPlugIn<IItemDurabilityChangedPlugIn>()!)
            .Setup(p => p.ItemDurabilityChangedAsync(It.IsAny<Item>(), false))
            .Returns(async () =>
            {
                entered.TrySetResult();
                await release.Task.ConfigureAwait(false);
            });
        return actionName == "repair-one"
            ? new ItemRepairAction().RepairItemAsync(player, equipSlot).AsTask()
            : new ItemRepairAction().RepairAllItemsAsync(player).AsTask();
    }

    private static Item SetupMerchant(Player player, int value)
    {
        var definition = new ItemDefinition
        {
            Width = 1,
            Height = 1,
            Durability = 30,
            Value = value,
            IsSellableToNpc = true,
        };
        var storeItem = new MUnique.OpenMU.Persistence.BasicModel.Item
        {
            Definition = definition,
            Durability = 30,
            ItemSlot = 0,
        };
        var merchantStore = new MUnique.OpenMU.Persistence.BasicModel.ItemStorage();
        merchantStore.Items.Add(storeItem);
        var npcDefinition = new MonsterDefinition { MerchantStore = merchantStore };
        player.OpenedNpc = new NonPlayerCharacter(null!, npcDefinition, null!);
        return storeItem;
    }

    private static Item CreateSellableItem(Player player, int value)
    {
        var definition = new ItemDefinition
        {
            Width = 1,
            Height = 1,
            Durability = 30,
            Value = value,
            IsSellableToNpc = true,
        };
        var item = EconomyFixture.NewItem(player, definition);
        item.Durability = 30;
        return item;
    }

    private static Item CreateRepairableItem(Player player, int value)
    {
        var itemSlot = new MUnique.OpenMU.Persistence.BasicModel.ItemSlotType();
        itemSlot.ItemSlots.Add(InventoryConstants.FirstEquippableItemSlotIndex);
        var definition = new ItemDefinition
        {
            Width = 1,
            Height = 1,
            Durability = 40,
            Value = value,
            IsSellableToNpc = true,
            ItemSlot = itemSlot,
        };
        var item = EconomyFixture.NewItem(player, definition);
        item.Durability = 10;
        return item;
    }

    private static void WrapInventory(
        Player player,
        Func<IInventoryStorage, MethodInfo, object?[]?, object?> interceptor)
    {
        var storagesField = typeof(Player).GetField("_storages", BindingFlags.Instance | BindingFlags.NonPublic)!;
        var storages = storagesField.GetValue(player)!;
        var inventoryProp = storages.GetType().GetProperty("Inventory", BindingFlags.Instance | BindingFlags.Public)!;
        var original = (IInventoryStorage)inventoryProp.GetValue(storages)!;
        var wrapped = EconomyProxy.Wrap<IInventoryStorage>((method, args) => interceptor(original, method, args));
        inventoryProp.SetValue(storages, wrapped);
    }
}
