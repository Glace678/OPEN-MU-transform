// 职责：验真存储与上下文的保存、投放失败以及提交后断线边界。
// 入口：NUnit；不变量：补偿恢复原对象与余额，已结算交易不被断线复活。
namespace MUnique.OpenMU.Tests.Economy;

using Moq;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.Views.Trade;

[TestFixture]
public class TransactionRollbackConsistencyTests
{
    [TestCase(1, false)]
    [TestCase(2, false)]
    [TestCase(3, false)]
    [TestCase(3, true)]
    [TestCase(4, false)]
    public async Task CraftRestoresInPlaceAndDeletesOrphansAsync(byte mode, bool throws)
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1))[0];
        await SyntheticRecipe.OpenAsync(player);
        var gear = EconomyFixture.NewItem(player);
        gear.Level = 5;
        gear.Durability = 17;
        gear.SocketCount = 2;
        var initial = player.PersistenceContext.CreateNew<ItemOptionLink>();
        initial.Index = 1;
        initial.Level = 2;
        gear.ItemOptions.Add(initial);
        var material = EconomyFixture.NewItem(player);
        Assert.That(await player.TemporaryStorage!.AddItemAsync(0, gear), Is.True);
        Assert.That(await player.TemporaryStorage.AddItemAsync(3, material), Is.True);
        player.Money = 500;
        var backup = player.BackupInventory = new BackupItemStorage(player.Inventory!.ItemStorage);
        fixture.Players[0].FailSave = mode == 3 && !throws;
        fixture.Players[0].ThrowOnSave = mode == 3 && throws;

        await new ItemCraftAction().MixItemsAsync(player, SyntheticRecipe.Number, mode);
        Assert.That(player.TemporaryStorage.Items.ToArray(), Is.EquivalentTo(new[] { gear, material }));
        Assert.That(player.TemporaryStorage.GetItem(0), Is.SameAs(gear));
        Assert.That(player.TemporaryStorage.GetItem(3), Is.SameAs(material));
        Assert.That((gear.Level, gear.Durability, gear.SocketCount), Is.EqualTo(((byte)5, 17d, 2)));
        Assert.That(gear.ItemOptions.Single(), Is.SameAs(initial));
        Assert.That((initial.Level, initial.Index), Is.EqualTo((2, 1)));
        Assert.That(player.BackupInventory, Is.SameAs(backup));
        Assert.That(player.Money, Is.EqualTo(500));
        Assert.That(fixture.Players[0].Attached.OfType<Item>(), Is.EquivalentTo(new[] { gear, material }));
    }

    [TestCase(false, false)]
    [TestCase(false, true)]
    [TestCase(true, false)]
    public async Task ShopCommitBoundaryAsync(bool commit, bool throws)
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2);
        var (buyer, seller) = (players[0], players[1]);
        var item = EconomyFixture.NewItem(seller);
        seller.PersistenceContext.Attach(item);
        var slot = InventoryConstants.FirstStoreItemSlotIndex;
        item.StorePrice = 45;
        await seller.ShopStorage!.AddItemAsync(slot, item);
        seller.ShopStorage.StoreOpen = true;
        buyer.Money = 100;
        fixture.FailNextTradeSave = !commit && !throws;
        fixture.ThrowTradeSave = throws;
        await new BuyRequestAction().BuyItemAsync(buyer, seller, slot);
        Assert.That((buyer.Money, seller.Money), Is.EqualTo(commit ? (55, 45) : (100, 0)));
        Assert.That(fixture.Players[0].Attached.Contains(item), Is.EqualTo(commit));
        Assert.That(fixture.Players[1].Attached.Contains(item), Is.EqualTo(!commit));
        Assert.That(seller.ShopStorage.GetItem(slot), commit ? Is.Null : Is.SameAs(item));
        Assert.That(item.StorePrice, Is.EqualTo(commit ? (int?)null : 45));
        var a = buyer.SelectedCharacter!.Inventory!;
        var b = seller.SelectedCharacter!.Inventory!;
        await buyer.DisconnectAsync();
        await seller.DisconnectAsync();
        Assert.That(a.Items.Count(i => ReferenceEquals(i, item)), Is.EqualTo(commit ? 1 : 0));
        Assert.That(a.Items.Concat(b.Items).Count(i => ReferenceEquals(i, item)), Is.EqualTo(1));
    }

    [TestCase(false, false)]
    [TestCase(false, true)]
    [TestCase(true, false)]
    public async Task TradeCommitBoundaryAsync(bool commit, bool throws)
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2);
        var (seller, buyer) = (players[0], players[1]);
        var item = EconomyFixture.NewItem(seller);
        seller.PersistenceContext.Attach(item);
        await seller.Inventory!.AddItemAsync(23, item);
        buyer.Money = 100;
        await OpenTradeAsync(seller, buyer);
        await new MoveItemAction().MoveItemAsync(seller, 23, Storages.Inventory, 1, Storages.Trade);
        Assert.That(seller.TemporaryStorage!.GetItem(1), Is.SameAs(item));
        await new TradeMoneyAction().TradeMoneyAsync(buyer, 27);
        fixture.FailNextTradeSave = !commit && !throws;
        fixture.ThrowTradeSave = throws;
        await ConfirmAsync(seller, buyer);
        Assert.That((buyer.Money, seller.Money), Is.EqualTo(commit ? (73, 27) : (100, 0)));
        Assert.That((seller.BackupInventory, buyer.BackupInventory), Is.EqualTo((null as object, null as object)));
        Assert.That(fixture.Players[0].Attached.Contains(item), Is.EqualTo(!commit));
        Assert.That(fixture.Players[1].Attached.Contains(item), Is.EqualTo(commit));
        var a = seller.SelectedCharacter!.Inventory!;
        var b = buyer.SelectedCharacter!.Inventory!;
        await seller.DisconnectAsync();
        await buyer.DisconnectAsync();
        Assert.That(b.Items.Count(i => ReferenceEquals(i, item)), Is.EqualTo(commit ? 1 : 0));
        Assert.That(a.Items.Concat(b.Items).Count(i => ReferenceEquals(i, item)), Is.EqualTo(1));
    }

    [TestCase(true, false, false)]
    [TestCase(false, true, false)]
    [TestCase(false, false, true)]
    public async Task TradeExtensionSlotRollbackRemovesItemFromTraderInventoryAsync(
        bool fullPartnerInventory,
        bool failSave,
        bool throwSave)
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2, (index, character) =>
        {
            if (index == 1)
            {
                character.InventoryExtensions = 1;
            }
        });
        var (trader, partner) = (players[0], players[1]);

        var extensionSlot = InventoryConstants.FirstExtensionItemSlotIndex;
        var partnerItem = EconomyFixture.NewItem(partner);
        partner.PersistenceContext.Attach(partnerItem);
        Assert.That(await partner.Inventory!.AddItemAsync(extensionSlot, partnerItem), Is.True);

        if (fullPartnerInventory)
        {
            await FillInventoryExceptSlotAsync(partner, extensionSlot);
        }

        var wideDef = new ItemDefinition { Width = 2, Height = 2 };
        var traderItem = EconomyFixture.NewItem(trader, wideDef);
        trader.PersistenceContext.Attach(traderItem);
        Assert.That(await trader.Inventory!.AddItemAsync(20, traderItem), Is.True);

        await OpenTradeAsync(partner, trader);
        await new MoveItemAction().MoveItemAsync(partner, extensionSlot, Storages.Inventory, 0, Storages.Trade);
        await new MoveItemAction().MoveItemAsync(trader, 20, Storages.Inventory, 0, Storages.Trade);

        fixture.FailNextTradeSave = failSave;
        fixture.ThrowTradeSave = throwSave;
        await ConfirmAsync(partner, trader);

        var traderStorage = trader.SelectedCharacter!.Inventory!;
        var partnerStorage = partner.SelectedCharacter!.Inventory!;
        Assert.That(partnerStorage.Items.Count(i => ReferenceEquals(i, partnerItem)), Is.EqualTo(1));
        Assert.That(traderStorage.Items.Count(i => ReferenceEquals(i, partnerItem)), Is.EqualTo(0));
        Assert.That(partnerItem.ItemSlot, Is.EqualTo(extensionSlot));
        Assert.That(partner.Inventory.GetItem(extensionSlot), Is.SameAs(partnerItem));
        Assert.That(traderStorage.Items.Count(i => ReferenceEquals(i, traderItem)), Is.EqualTo(1));
        Assert.That(partnerStorage.Items.Count(i => ReferenceEquals(i, traderItem)), Is.EqualTo(0));

        await trader.DisconnectAsync();
        await partner.DisconnectAsync();
        Assert.That(partnerStorage.Items.Count(i => ReferenceEquals(i, partnerItem)), Is.EqualTo(1));
        Assert.That(traderStorage.Items.Count(i => ReferenceEquals(i, partnerItem)), Is.EqualTo(0));
    }

    private static async Task FillInventoryExceptSlotAsync(Player player, byte excludedSlot)
    {
        var firstSlot = (byte)(InventoryConstants.LastEquippableItemSlotIndex + 1);
        for (byte slot = firstSlot; slot < player.InventorySize; slot++)
        {
            if (slot == excludedSlot)
            {
                continue;
            }

            Assert.That(await player.Inventory!.AddItemAsync(slot, EconomyFixture.NewItem(player)), Is.True);
        }
    }

    [TestCase(false)]
    [TestCase(true)]
    public async Task MoveRefusedAfterRemovalAsync(bool throws)
    {
        var player = (await new EconomyFixture().CreateAsync(1))[0];
        var vault = new Mock<IStorage>();
        vault.Setup(v => v.AddItemAsync(0, It.IsAny<Item>())).Returns(() => throws
            ? ValueTask.FromException<bool>(new InvalidOperationException("Placement failed."))
            : ValueTask.FromResult(false));
        player.Vault = vault.Object;
        player.OpenedNpc = new NonPlayerCharacter(null!, new MonsterDefinition { NpcWindow = NpcWindow.VaultStorage },
            null!);
        Assert.That(await player.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened), Is.True);
        var item = EconomyFixture.NewItem(player);
        item.StorePrice = 17;
        await player.Inventory!.AddItemAsync(22, item);
        await new MoveItemAction().MoveItemAsync(player, 22, Storages.Inventory, 0, Storages.Vault);
        Assert.That(player.Inventory.GetItem(22), Is.SameAs(item));
        Assert.That(item.StorePrice, Is.EqualTo(17));
        Assert.That(player.Inventory.Items.Count(), Is.EqualTo(1));
        vault.Verify(v => v.AddItemAsync(0, item), Times.Once);
    }

    [Test]
    public async Task SuccessfulVaultMoveSurvivesDisconnectAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1))[0];
        var accountStorage = player.PersistenceContext.CreateNew<ItemStorage>();
        var vault = new Storage(InventoryConstants.WarehouseSize, accountStorage);
        player.Vault = vault;
        player.OpenedNpc = new NonPlayerCharacter(null!, new MonsterDefinition { NpcWindow = NpcWindow.VaultStorage },
            null!);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened);
        var inventory = player.SelectedCharacter!.Inventory!;
        var item = EconomyFixture.NewItem(player);
        await player.Inventory!.AddItemAsync(22, item);
        await new MoveItemAction().MoveItemAsync(player, 22, Storages.Inventory, 0, Storages.Vault);
        Assert.That(vault.GetItem(0), Is.SameAs(item));
        Assert.That(await player.SaveProgressAsync(), Is.True);
        await player.DisconnectAsync();
        Assert.That(accountStorage.Items.Single(), Is.SameAs(item));
        Assert.That(inventory.Items, Is.Empty);
    }

    [Test]
    public async Task DeadMidTradeDisconnectRestoresInventoryMoneyAsync()
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2);
        var (seller, buyer) = (players[0], players[1]);
        buyer.Money = 100;
        var buyerInventory = buyer.SelectedCharacter!.Inventory!;
        await OpenTradeAsync(seller, buyer);
        await new TradeMoneyAction().TradeMoneyAsync(buyer, 27);
        Assert.That(buyerInventory.Money, Is.EqualTo(73));
        Assert.That(await buyer.PlayerState.TryAdvanceToAsync(PlayerState.Dead), Is.True);

        await buyer.DisconnectAsync();

        Assert.That(buyerInventory.Money, Is.EqualTo(100));
        Assert.That(buyer.BackupInventory, Is.Null);
    }

    [Test]
    public async Task InventoryStorageMoneyHelpersMutateActualInventoryAndEnforceLimitsAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1))[0];
        var actualInventory = player.SelectedCharacter!.Inventory!;
        player.GameContext.Configuration.MaximumInventoryMoney = 500;
        var inventoryStorage = new InventoryStorage(player, player.GameContext);

        Assert.That(inventoryStorage.TryAddMoney(300), Is.True);
        Assert.That(actualInventory.Money, Is.EqualTo(300));
        Assert.That(inventoryStorage.TryAddMoney(201), Is.False);
        Assert.That(inventoryStorage.TryAddMoney(-1), Is.False);
        Assert.That(inventoryStorage.TryAddMoney(int.MaxValue), Is.False);
        Assert.That(actualInventory.Money, Is.EqualTo(300));

        Assert.That(inventoryStorage.TryRemoveMoney(120), Is.True);
        Assert.That(actualInventory.Money, Is.EqualTo(180));
        Assert.That(inventoryStorage.TryRemoveMoney(-1), Is.False);
        Assert.That(inventoryStorage.TryRemoveMoney(181), Is.False);
        Assert.That(actualInventory.Money, Is.EqualTo(180));
    }

    [Test]
    public async Task BackupItemStorageCapturesActualInventoryMoneyThroughAdapterAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1))[0];
        player.Money = 425;

        var backup = new BackupItemStorage(player.Inventory!.ItemStorage);
        player.Money = 100;

        Assert.That(backup.Money, Is.EqualTo(425));
        Assert.That(player.SelectedCharacter!.Inventory!.Money, Is.EqualTo(100));
    }

    internal static async Task OpenTradeAsync(Player seller, Player buyer)
    {
        Assert.That(await new TradeRequestAction().RequestTradeAsync(seller, buyer), Is.True);
        await new TradeAcceptAction().HandleTradeAcceptAsync(buyer, true);
    }

    internal static async Task ConfirmAsync(Player seller, Player buyer)
    {
        var action = new TradeButtonAction();
        await action.TradeButtonChangedAsync(seller, TradeButtonState.Checked);
        await action.TradeButtonChangedAsync(buyer, TradeButtonState.Checked);
    }
}
