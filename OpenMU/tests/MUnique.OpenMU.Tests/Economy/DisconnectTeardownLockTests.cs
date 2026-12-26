// <copyright file="DisconnectTeardownLockTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 职责：验证断线清理、周期存档、销毁与个人商店结算在锁边界下的原子性与金钱守恒。
// 入口：NUnit；协作：EconomyFixture、BuyRequestAction、PeriodicSaveProgressPlugIn。
// 不变量：不依赖睡眠时序；全链路零并发上下文重叠、零 Zen 复制或蒸发。
namespace MUnique.OpenMU.Tests.Economy;

using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.Interfaces;

/// <summary>
/// Deterministic concurrency and regression tests for OMU-06 disconnect teardown locking.
/// </summary>
[TestFixture]
public class DisconnectTeardownLockTests
{
    private static readonly byte StoreSlot = InventoryConstants.FirstStoreItemSlotIndex;
    private const int InitialBuyerZen = 100;
    private const int ItemPrice = 45;
    private static readonly TimeSpan GateTimeout = TimeSpan.FromSeconds(5);

    /// <summary>
    /// Buyer disconnect during an in-flight store commit waits for persistence exclusivity and conserves Zen.
    /// </summary>
    [Test]
    public async Task BuyerDisconnectDuringStoreCommitConservesZenAndItemAsync()
    {
        var (fixture, buyer, seller, item) = await SetupOpenStoreAsync().ConfigureAwait(false);
        var buyerInventory = buyer.SelectedCharacter!.Inventory!;
        var sellerInventory = seller.SelectedCharacter!.Inventory!;
        var (inSave, releaseSave) = CreateGate();
        fixture.NextTradeBeforeSaveAsync = async () =>
        {
            inSave.TrySetResult();
            await releaseSave.Task.ConfigureAwait(false);
        };

        var buyTask = new BuyRequestAction().BuyItemAsync(buyer, seller, StoreSlot).AsTask();
        await inSave.Task.WaitAsync(GateTimeout).ConfigureAwait(false);

        var disconnectTask = RunDetachedAsync(() => buyer.DisconnectAndWaitAsync().AsTask());
        Assert.That(disconnectTask.IsCompleted, Is.False);
        Assert.That(buyer.SelectedCharacter, Is.Not.Null);

        releaseSave.SetResult();
        await Task.WhenAll(buyTask, disconnectTask).WaitAsync(GateTimeout).ConfigureAwait(false);

        Assert.That(buyerInventory.Money, Is.EqualTo(InitialBuyerZen - ItemPrice));
        Assert.That(sellerInventory.Money, Is.EqualTo(ItemPrice));
        Assert.That(buyerInventory.Money + sellerInventory.Money, Is.EqualTo(InitialBuyerZen));
        Assert.That(buyerInventory.Items.Count(i => ReferenceEquals(i, item)), Is.EqualTo(1));
        Assert.That(sellerInventory.Items.Count(i => ReferenceEquals(i, item)), Is.Zero);
        Assert.That(buyer.SelectedCharacter, Is.Null);
        Assert.That(fixture.Players.Concat(fixture.Trades).Sum(m => m.Overlaps), Is.Zero);
    }

    /// <summary>
    /// Seller disconnect during an in-flight store commit conserves Zen and closes the store before final save.
    /// </summary>
    [Test]
    public async Task SellerDisconnectDuringStoreCommitConservesZenAndClosesStoreAsync()
    {
        var (fixture, buyer, seller, item) = await SetupOpenStoreAsync().ConfigureAwait(false);
        var buyerInventory = buyer.SelectedCharacter!.Inventory!;
        var sellerCharacter = seller.SelectedCharacter!;
        var sellerInventory = sellerCharacter.Inventory!;
        var (inSave, releaseSave) = CreateGate();
        fixture.NextTradeBeforeSaveAsync = async () =>
        {
            inSave.TrySetResult();
            await releaseSave.Task.ConfigureAwait(false);
        };

        var buyTask = new BuyRequestAction().BuyItemAsync(buyer, seller, StoreSlot).AsTask();
        await inSave.Task.WaitAsync(GateTimeout).ConfigureAwait(false);

        var disconnectTask = RunDetachedAsync(() => seller.DisconnectAndWaitAsync().AsTask());
        Assert.That(disconnectTask.IsCompleted, Is.False);
        Assert.That(seller.SelectedCharacter, Is.Not.Null);

        releaseSave.SetResult();
        await Task.WhenAll(buyTask, disconnectTask).WaitAsync(GateTimeout).ConfigureAwait(false);

        Assert.That(buyerInventory.Money, Is.EqualTo(InitialBuyerZen - ItemPrice));
        Assert.That(sellerInventory.Money, Is.EqualTo(ItemPrice));
        Assert.That(buyerInventory.Money + sellerInventory.Money, Is.EqualTo(InitialBuyerZen));
        Assert.That(buyerInventory.Items.Count(i => ReferenceEquals(i, item)), Is.EqualTo(1));
        Assert.That(sellerInventory.Items.Count(i => ReferenceEquals(i, item)), Is.Zero);
        Assert.That(seller.SelectedCharacter, Is.Null);
        Assert.That(sellerCharacter.IsStoreOpened, Is.False);
        Assert.That(fixture.Players.Concat(fixture.Trades).Sum(m => m.Overlaps), Is.Zero);
    }

    /// <summary>
    /// Seller disconnect during a failing store commit waits until rollback debits the seller, preventing Zen duplication.
    /// </summary>
    [TestCase(false)]
    [TestCase(true)]
    public async Task SellerDisconnectDuringFailedStoreCommitRollsBackWithoutZenDuplicationAsync(bool throwsOnSave)
    {
        var (fixture, buyer, seller, item) = await SetupOpenStoreAsync().ConfigureAwait(false);
        var buyerInventory = buyer.SelectedCharacter!.Inventory!;
        var sellerCharacter = seller.SelectedCharacter!;
        var sellerInventory = sellerCharacter.Inventory!;
        fixture.FailNextTradeSave = !throwsOnSave;
        fixture.ThrowTradeSave = throwsOnSave;
        var (inSave, releaseSave) = CreateGate();
        fixture.NextTradeBeforeSaveAsync = async () =>
        {
            inSave.TrySetResult();
            await releaseSave.Task.ConfigureAwait(false);
        };

        var buyTask = new BuyRequestAction().BuyItemAsync(buyer, seller, StoreSlot).AsTask();
        await inSave.Task.WaitAsync(GateTimeout).ConfigureAwait(false);

        var disconnectTask = RunDetachedAsync(() => seller.DisconnectAndWaitAsync().AsTask());
        Assert.That(disconnectTask.IsCompleted, Is.False);
        Assert.That(seller.SelectedCharacter, Is.Not.Null);

        releaseSave.SetResult();
        await Task.WhenAll(buyTask, disconnectTask).WaitAsync(GateTimeout).ConfigureAwait(false);

        Assert.That(buyerInventory.Money, Is.EqualTo(InitialBuyerZen));
        Assert.That(sellerInventory.Money, Is.Zero);
        Assert.That(buyerInventory.Money + sellerInventory.Money, Is.EqualTo(InitialBuyerZen));
        Assert.That(sellerInventory.Items.Count(i => ReferenceEquals(i, item)), Is.EqualTo(1));
        Assert.That(buyerInventory.Items.Count(i => ReferenceEquals(i, item)), Is.Zero);
        Assert.That(item.ItemSlot, Is.EqualTo(StoreSlot));
        Assert.That(item.StorePrice, Is.EqualTo(ItemPrice));
        Assert.That(seller.SelectedCharacter, Is.Null);
        Assert.That(sellerCharacter.IsStoreOpened, Is.False);
        Assert.That(fixture.Players.Concat(fixture.Trades).Sum(m => m.Overlaps), Is.Zero);
    }

    /// <summary>
    /// Disconnect teardown waits for an in-flight periodic save before mutating character state.
    /// </summary>
    [Test]
    public async Task DisconnectDuringPeriodicSaveWaitsForExclusivePersistenceAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        var context = (GameContext)player.GameContext;
        await context.AddPlayerAsync(player).ConfigureAwait(false);
        var character = player.SelectedCharacter!;
        var item = EconomyFixture.NewItem(player);
        item.StorePrice = ItemPrice;
        Assert.That(await player.ShopStorage!.AddItemAsync(StoreSlot, item).ConfigureAwait(false), Is.True);
        player.ShopStorage.StoreOpen = true;

        var (inSave, releaseSave) = CreateGate();
        var meter = fixture.Players[0];
        meter.BeforeSaveAsync = async () =>
        {
            meter.BeforeSaveAsync = null;
            inSave.TrySetResult();
            await releaseSave.Task.ConfigureAwait(false);
        };

        var periodicSaveTask = new PeriodicSaveProgressPlugIn().ExecuteTaskAsync(context).AsTask();
        await inSave.Task.WaitAsync(GateTimeout).ConfigureAwait(false);

        var disconnectTask = RunDetachedAsync(() => player.DisconnectAndWaitAsync().AsTask());
        Assert.That(disconnectTask.IsCompleted, Is.False);
        Assert.That(player.SelectedCharacter, Is.SameAs(character));
        Assert.That(character.IsStoreOpened, Is.True);

        releaseSave.SetResult();
        await Task.WhenAll(periodicSaveTask, disconnectTask).WaitAsync(GateTimeout).ConfigureAwait(false);

        Assert.That(meter.Overlaps, Is.Zero);
        Assert.That(player.SelectedCharacter, Is.Null);
        Assert.That(character.IsStoreOpened, Is.False);
    }

    /// <summary>
    /// Disconnecting the higher-InstanceId participant during an active trade cancels cleanly without lock-order errors.
    /// </summary>
    [Test]
    public async Task HighInstanceIdDisconnectDuringTradeDoesNotViolateLockOrderAsync()
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2).ConfigureAwait(false);
        var (low, high) = players[0].PlayerState.InstanceId < players[1].PlayerState.InstanceId
            ? (players[0], players[1])
            : (players[1], players[0]);
        var item = EconomyFixture.NewItem(high);
        Assert.That(await high.Inventory!.AddItemAsync(20, item).ConfigureAwait(false), Is.True);
        await TransactionRollbackConsistencyTests.OpenTradeAsync(low, high).ConfigureAwait(false);
        await new MoveItemAction().MoveItemAsync(high, 20, Storages.Inventory, 0, Storages.Trade)
            .ConfigureAwait(false);
        var highInventory = high.SelectedCharacter!.Inventory!;

        Assert.DoesNotThrowAsync(async () => await high.DisconnectAndWaitAsync().ConfigureAwait(false));

        Assert.That(low.TradingPartner, Is.Null);
        Assert.That(high.TradingPartner, Is.Null);
        Assert.That(highInventory.Items.Count(i => ReferenceEquals(i, item)), Is.EqualTo(1));
        Assert.That(fixture.Players.Sum(m => m.Overlaps), Is.Zero);
    }

    /// <summary>
    /// DisposeAsyncCore serializes PersistenceContext.Dispose() with RunPersistenceExclusiveAsync.
    /// </summary>
    [Test]
    public async Task DisposeAsyncCoreSerializesPersistenceContextDisposeAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        var meter = fixture.Players[0];
        var (entered, release) = CreateGate();

        var holdLockTask = RunDetachedAsync(() => player.RunPersistenceExclusiveAsync(async () =>
        {
            entered.TrySetResult();
            await release.Task.ConfigureAwait(false);
        }).AsTask());
        await entered.Task.WaitAsync(GateTimeout).ConfigureAwait(false);

        var disposeTask = RunDetachedAsync(() => player.DisposeAsync().AsTask());
        Assert.That(disposeTask.IsCompleted, Is.False);
        Assert.That(meter.DisposeCalls, Is.Zero);

        release.SetResult();
        await Task.WhenAll(holdLockTask, disposeTask).WaitAsync(GateTimeout).ConfigureAwait(false);

        Assert.That(meter.DisposeCalls, Is.EqualTo(1));
        Assert.That(meter.Overlaps, Is.Zero);
    }

    /// <summary>
    /// BuyRequestAction rejects participants who are not EnteredWorld, alive, character-bound, and on the same map.
    /// </summary>
    [TestCase("npc_dialog")]
    [TestCase("dead_seller")]
    [TestCase("dead_buyer")]
    [TestCase("detached_seller")]
    [TestCase("different_map")]
    public async Task BuyRequestActionRejectsInvalidWorldStateAsync(string scenario)
    {
        var (_, buyer, seller, item) = await SetupOpenStoreAsync().ConfigureAwait(false);
        var sellerInventory = seller.SelectedCharacter!.Inventory!;
        var buyerInventory = buyer.SelectedCharacter!.Inventory!;
        await ApplyInvalidWorldStateAsync(buyer, seller, scenario).ConfigureAwait(false);

        await new BuyRequestAction().BuyItemAsync(buyer, seller, StoreSlot).ConfigureAwait(false);

        Assert.That(buyerInventory.Money, Is.EqualTo(InitialBuyerZen));
        Assert.That(sellerInventory.Money, Is.Zero);
        Assert.That(sellerInventory.Items.Count(i => ReferenceEquals(i, item)), Is.EqualTo(1));
        Assert.That(buyerInventory.Items.Count(i => ReferenceEquals(i, item)), Is.Zero);
    }

    /// <summary>
    /// BuyRequestAction re-checks world state under StoreLock after acquiring it.
    /// </summary>
    [Test]
    public async Task BuyRequestActionRechecksWorldStateUnderStoreLockAsync()
    {
        var (_, buyer, seller, item) = await SetupOpenStoreAsync().ConfigureAwait(false);
        var storeLease = await seller.ShopStorage!.StoreLock.LockAsync().ConfigureAwait(false);
        Task buyTask;
        try
        {
            buyTask = RunDetachedAsync(() => new BuyRequestAction().BuyItemAsync(buyer, seller, StoreSlot).AsTask());
            Assert.That(buyTask.IsCompleted, Is.False);
            seller.IsAlive = false;
        }
        finally
        {
            storeLease.Dispose();
        }

        await buyTask.WaitAsync(GateTimeout).ConfigureAwait(false);

        Assert.That(buyer.Money, Is.EqualTo(InitialBuyerZen));
        Assert.That(seller.Money, Is.Zero);
        Assert.That(seller.ShopStorage.GetItem(StoreSlot), Is.SameAs(item));
    }

    /// <summary>
    /// RegisterWalletBalanceAsync fails closed before ledger.SaveChangesAsync when an inventory has Guid.Empty.
    /// </summary>
    [TestCase(true)]
    [TestCase(false)]
    public async Task RegisterWalletBalanceFailsClosedOnEmptyInventoryIdAsync(bool detachBuyerId)
    {
        var (fixture, buyer, seller, item) = await SetupOpenStoreAsync().ConfigureAwait(false);
        var target = detachBuyerId ? buyer : seller;
        var existing = target.SelectedCharacter!.Inventory!;
        var emptyIdInventory = new Mock<ItemStorage>();
        emptyIdInventory.SetupAllProperties();
        emptyIdInventory.Setup(i => i.Items).Returns(existing.Items);
        emptyIdInventory.Object.Money = existing.Money;
        target.SelectedCharacter.Inventory = emptyIdInventory.Object;

        await new BuyRequestAction().BuyItemAsync(buyer, seller, StoreSlot).ConfigureAwait(false);

        Assert.That(fixture.Trades.Count, Is.EqualTo(1));
        Assert.That(fixture.Trades.Single().SaveCalls, Is.Zero);
        Assert.That(buyer.Money, Is.EqualTo(InitialBuyerZen));
        Assert.That(seller.Money, Is.Zero);
        Assert.That(seller.ShopStorage!.GetItem(StoreSlot), Is.SameAs(item));
    }

    /// <summary>
    /// Zero-value inventory money mutations return false when SelectedCharacter is null.
    /// </summary>
    [Test]
    public async Task ZeroMoneyMutationsFailClosedWhenSelectedCharacterIsNullAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        await player.RemoveFromGameAsync().ConfigureAwait(false);

        Assert.That(player.SelectedCharacter, Is.Null);
        Assert.That(player.TryAddInventoryMoney(0), Is.False);
        Assert.That(player.TryRemoveInventoryMoney(0), Is.False);
    }

    private static async Task<(EconomyFixture Fixture, Player Buyer, Player Seller, Item Item)> SetupOpenStoreAsync()
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2).ConfigureAwait(false);
        var (buyer, seller) = (players[0], players[1]);
        var item = EconomyFixture.NewItem(seller);
        item.StorePrice = ItemPrice;
        Assert.That(await seller.ShopStorage!.AddItemAsync(StoreSlot, item).ConfigureAwait(false), Is.True);
        seller.ShopStorage.StoreOpen = true;
        buyer.Money = InitialBuyerZen;
        return (fixture, buyer, seller, item);
    }

    private static async Task ApplyInvalidWorldStateAsync(Player buyer, Player seller, string scenario)
    {
        switch (scenario)
        {
            case "npc_dialog":
                Assert.That(await seller.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened)
                    .ConfigureAwait(false), Is.True);
                break;
            case "dead_seller":
                seller.IsAlive = false;
                break;
            case "dead_buyer":
                buyer.IsAlive = false;
                break;
            case "detached_seller":
                await seller.SetSelectedCharacterAsync(null).ConfigureAwait(false);
                break;
            case "different_map":
                var otherMap = new Mock<GameMapDefinition>();
                otherMap.SetupAllProperties();
                otherMap.Setup(m => m.DropItemGroups).Returns(new List<DropItemGroup>());
                otherMap.Setup(m => m.MonsterSpawns).Returns(new List<MonsterSpawnArea>());
                otherMap.Setup(m => m.ExitGates).Returns(new List<ExitGate>());
                otherMap.Object.Number = 1;
                otherMap.Object.TerrainData = new byte[ushort.MaxValue + 3];
                buyer.GameContext.Configuration.Maps.Add(otherMap.Object);
                await seller.WarpToAsync(new ExitGate { Map = otherMap.Object, X1 = 10, X2 = 10, Y1 = 10, Y2 = 10 })
                    .ConfigureAwait(false);
                await seller.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
                break;
        }
    }

    private static (TaskCompletionSource Entered, TaskCompletionSource Release) CreateGate()
        => (
            new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously),
            new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously));

    private static Task RunDetachedAsync(Func<Task> action)
    {
        using (ExecutionContext.SuppressFlow())
        {
            return Task.Run(action);
        }
    }
}
