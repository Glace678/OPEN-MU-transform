// 职责：验证个人商店锁顺序统一、开店移除防护与价格边界一致性。
// 入口：NUnit；协作者：OpenStoreAction、CloseStoreAction、SetItemPriceAction、MoveItemAction、BuyRequestAction、ShopStorage。
// 不变量：开店期间库存与价格不可被并发篡改或丢失，0 与超上限价格在开店与购买入口一致拒绝。
namespace MUnique.OpenMU.Tests.Economy;

using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;

[TestFixture]
public class PersonalStoreConcurrencyAndValidationTests
{
    private const int StressRounds = 120;
    private static readonly byte StoreSlotA = InventoryConstants.FirstStoreItemSlotIndex;
    private static readonly byte StoreSlotB = (byte)(InventoryConstants.FirstStoreItemSlotIndex + 1);
    private const byte InventorySlot = 24;

    private readonly OpenStoreAction _openStore = new();
    private readonly CloseStoreAction _closeStore = new();
    private readonly SetItemPriceAction _setItemPrice = new();
    private readonly MoveItemAction _moveItem = new();
    private readonly BuyRequestAction _buyRequest = new();

    [Test]
    public async Task ConcurrentIntraStoreMoveAndOpenStoreNeverLosesItemAsync()
    {
        var fixture = new EconomyFixture { YieldOnSave = true };
        var players = await fixture.CreateAsync(1);
        var seller = players[0];
        var item = EconomyFixture.NewItem(seller);
        Assert.That(await seller.ShopStorage!.AddItemAsync(StoreSlotA, item), Is.True);

        for (var round = 0; round < StressRounds; round++)
        {
            await this.ResetStoreItemAsync(seller, item, StoreSlotA, 150);
            var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var moveTask = Task.Run(async () =>
            {
                await start.Task;
                await this._moveItem.MoveItemAsync(
                    seller, StoreSlotA, Storages.PersonalStore, StoreSlotB, Storages.PersonalStore);
            });
            var openTask = Task.Run(async () =>
            {
                await start.Task;
                await this._openStore.OpenStoreAsync(seller, "intra-move-race");
            });

            start.SetResult();
            await Task.WhenAll(moveTask, openTask).WaitAsync(TimeSpan.FromSeconds(5));

            Assert.That(seller.ShopStorage.Items.Count(), Is.EqualTo(1));
            Assert.That(seller.Inventory!.Items.Count(), Is.Zero);
            if (seller.ShopStorage.StoreOpen)
            {
                Assert.That(seller.ShopStorage.GetItem(StoreSlotA), Is.SameAs(item));
                Assert.That(item.StorePrice, Is.EqualTo(150));
            }
            else
            {
                Assert.That(seller.ShopStorage.GetItem(StoreSlotB), Is.SameAs(item));
                Assert.That(item.StorePrice, Is.Null);
            }
        }
    }

    [Test]
    public async Task ConcurrentStoreToInventoryMoveAndOpenStorePreservesConservationAsync()
    {
        var fixture = new EconomyFixture { YieldOnSave = true };
        var players = await fixture.CreateAsync(1);
        var seller = players[0];
        var item = EconomyFixture.NewItem(seller);
        Assert.That(await seller.ShopStorage!.AddItemAsync(StoreSlotA, item), Is.True);

        for (var round = 0; round < StressRounds; round++)
        {
            await this.ResetStoreItemAsync(seller, item, StoreSlotA, 250);
            var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var moveTask = Task.Run(async () =>
            {
                await start.Task;
                await this._moveItem.MoveItemAsync(
                    seller, StoreSlotA, Storages.PersonalStore, InventorySlot, Storages.Inventory);
            });
            var openTask = Task.Run(async () =>
            {
                await start.Task;
                await this._openStore.OpenStoreAsync(seller, "store-to-inv-race");
            });

            start.SetResult();
            await Task.WhenAll(moveTask, openTask).WaitAsync(TimeSpan.FromSeconds(5));

            var totalItems = seller.ShopStorage.Items.Count() + seller.Inventory!.Items.Count();
            Assert.That(totalItems, Is.EqualTo(1));
            if (seller.ShopStorage.StoreOpen)
            {
                Assert.That(seller.ShopStorage.GetItem(StoreSlotA), Is.SameAs(item));
                Assert.That(item.StorePrice, Is.EqualTo(250));
            }
            else
            {
                Assert.That(seller.Inventory.GetItem(InventorySlot), Is.SameAs(item));
                Assert.That(item.StorePrice, Is.Null);
            }
        }
    }

    [Test]
    public async Task OpenStoreRejectsDirectRemoveItemWhileBuyRequestSettlesAndAutoClosesAsync()
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2);
        var seller = players[0];
        var buyer = players[1];
        buyer.Money = 500;
        var item = EconomyFixture.NewItem(seller);
        item.StorePrice = 120;
        Assert.That(await seller.ShopStorage!.AddItemAsync(StoreSlotA, item), Is.True);

        await this._openStore.OpenStoreAsync(seller, "guarded-shop");
        Assert.That(seller.ShopStorage.StoreOpen, Is.True);

        Assert.ThrowsAsync<InvalidOperationException>(
            async () => await seller.ShopStorage.RemoveItemAsync(item));
        Assert.That(seller.ShopStorage.GetItem(StoreSlotA), Is.SameAs(item));
        Assert.That(seller.ShopStorage.StoreOpen, Is.True);

        await this._buyRequest.BuyItemAsync(buyer, seller, StoreSlotA);

        Assert.That(seller.ShopStorage.StoreOpen, Is.False);
        Assert.That(seller.ShopStorage.Items.Count(), Is.Zero);
        Assert.That(buyer.Inventory!.Items.Contains(item), Is.True);
        Assert.That(buyer.Money, Is.EqualTo(380));
        Assert.That(seller.Money, Is.EqualTo(120));
    }

    [Test]
    public async Task ConcurrentSetPriceAndOpenStoreNeverMutatesOpenStorePriceAsync()
    {
        var fixture = new EconomyFixture { YieldOnSave = true };
        var players = await fixture.CreateAsync(1);
        var seller = players[0];
        seller.Attributes![Stats.Level] = 10;
        var item = EconomyFixture.NewItem(seller);
        Assert.That(await seller.ShopStorage!.AddItemAsync(StoreSlotA, item), Is.True);

        for (var round = 0; round < StressRounds; round++)
        {
            await this.ResetStoreItemAsync(seller, item, StoreSlotA, 300);
            var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var clearPriceTask = Task.Run(async () =>
            {
                await start.Task;
                await this._setItemPrice.SetPriceAsync(seller, StoreSlotA, 0);
            });
            var openTask = Task.Run(async () =>
            {
                await start.Task;
                await this._openStore.OpenStoreAsync(seller, "price-race");
            });

            start.SetResult();
            await Task.WhenAll(clearPriceTask, openTask).WaitAsync(TimeSpan.FromSeconds(5));

            if (seller.ShopStorage.StoreOpen)
            {
                Assert.That(item.StorePrice, Is.EqualTo(300));
            }
            else
            {
                Assert.That(item.StorePrice, Is.Null);
            }
        }
    }

    [Test]
    public async Task SetItemPriceRejectsNonEnteredWorldAndEnforcesPriceBoundsAsync()
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(1);
        var seller = players[0];
        seller.Attributes![Stats.Level] = 10;
        seller.GameContext.Configuration.MaximumInventoryMoney = 1_000;
        var item = EconomyFixture.NewItem(seller);
        item.StorePrice = 200;
        Assert.That(await seller.ShopStorage!.AddItemAsync(StoreSlotA, item), Is.True);

        Assert.That(await seller.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened), Is.True);
        await this._setItemPrice.SetPriceAsync(seller, StoreSlotA, 400);
        Assert.That(item.StorePrice, Is.EqualTo(200));

        Assert.That(await seller.PlayerState.TryAdvanceToAsync(PlayerState.EnteredWorld), Is.True);
        await this._setItemPrice.SetPriceAsync(seller, StoreSlotA, -1);
        Assert.That(item.StorePrice, Is.EqualTo(200));

        await this._setItemPrice.SetPriceAsync(seller, StoreSlotA, 1_001);
        Assert.That(item.StorePrice, Is.EqualTo(200));

        await this._setItemPrice.SetPriceAsync(seller, StoreSlotA, 0);
        Assert.That(item.StorePrice, Is.Null);
    }

    [TestCase(0)]
    [TestCase(-5)]
    [TestCase(1_001)]
    public async Task ZeroNegativeAndOverLimitPricesAreRejectedByOpenStoreAndBuyRequestAsync(int invalidPrice)
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2);
        var seller = players[0];
        var buyer = players[1];
        seller.GameContext.Configuration.MaximumInventoryMoney = 1_000;
        buyer.Money = 1_000;
        var item = EconomyFixture.NewItem(seller);
        item.StorePrice = invalidPrice;
        Assert.That(await seller.ShopStorage!.AddItemAsync(StoreSlotA, item), Is.True);

        await this._openStore.OpenStoreAsync(seller, "invalid-price-shop");
        Assert.That(seller.ShopStorage.StoreOpen, Is.False);

        // Simulate legacy persisted open store state with an invalid StorePrice.
        seller.ShopStorage.StoreOpen = true;
        await this._buyRequest.BuyItemAsync(buyer, seller, StoreSlotA);

        Assert.That(seller.ShopStorage.GetItem(StoreSlotA), Is.SameAs(item));
        Assert.That(buyer.Inventory!.Items.Count(), Is.Zero);
        Assert.That(buyer.Money, Is.EqualTo(1_000));
        Assert.That(seller.Money, Is.Zero);
    }

    [Test]
    public async Task StoreLifecycleActionsSerializeWithPersistenceSavesWithoutOverlapAsync()
    {
        var fixture = new EconomyFixture { YieldOnSave = true };
        var players = await fixture.CreateAsync(1);
        var seller = players[0];
        seller.Attributes![Stats.Level] = 10;
        var item = EconomyFixture.NewItem(seller);
        item.StorePrice = 50;
        Assert.That(await seller.ShopStorage!.AddItemAsync(StoreSlotA, item), Is.True);

        for (var round = 0; round < 40; round++)
        {
            seller.SelectedCharacter!.StoreName = "restore-shop";
            seller.SelectedCharacter.IsStoreOpened = true;
            await Task.WhenAll(
                Task.Run(() => this._openStore.RestoreAfterEnterWorldAsync(seller, true).AsTask()),
                Task.Run(() => this._closeStore.CloseStoreAsync(seller).AsTask()),
                Task.Run(() => seller.SaveProgressAsync().AsTask())).WaitAsync(TimeSpan.FromSeconds(5));
        }

        Assert.That(fixture.Players.Sum(meter => meter.Overlaps), Is.Zero);
    }

    private async ValueTask ResetStoreItemAsync(Player seller, Item item, byte targetSlot, int price)
    {
        if (seller.ShopStorage!.StoreOpen)
        {
            await this._closeStore.CloseStoreAsync(seller);
        }

        if (seller.Inventory!.Items.Contains(item))
        {
            await seller.Inventory.RemoveItemAsync(item);
        }

        if (seller.ShopStorage.Items.Contains(item))
        {
            await seller.ShopStorage.RemoveItemAsync(item);
        }

        item.StorePrice = price;
        Assert.That(await seller.ShopStorage.AddItemAsync(targetSlot, item), Is.True);
    }
}
