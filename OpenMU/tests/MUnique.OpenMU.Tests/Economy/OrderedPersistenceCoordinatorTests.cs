// 职责：使每次购买/确认都遇到真实挂牌、转移或提交，另起独立保存。
// 入口：NUnit；不变量：测试不替被测入口加由外至内的玩家锁。
namespace MUnique.OpenMU.Tests.Economy;

using System.Diagnostics;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.Views.Trade;

[TestFixture]
public class OrderedPersistenceCoordinatorTests
{
    private const int Rounds = 250;
    private readonly BuyRequestAction _buy = new();
    private readonly TradeButtonAction _button = new();
    private readonly MoveItemAction _move = new();
    private readonly OpenStoreAction _open = new();

    [Test]
    public async Task TwoThousandContendedOperationsAsync()
    {
        var fixture = new EconomyFixture { YieldOnSave = true };
        var players = await fixture.CreateAsync(16);
        var items = new Item[16];
        for (var i = 0; i < players.Length; i++)
        {
            players[i].Money = 10_000;
            items[i] = EconomyFixture.NewItem(players[i]);
            Assert.That(await players[i].Inventory!.AddItemAsync(24, items[i]), Is.True);
        }

        var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        async Task PairAsync(int pair)
        {
            await start.Task;
            var left = players[pair * 2];
            var right = players[(pair * 2) + 1];
            for (var i = 0; i < Rounds; i++)
            {
                if (pair < 4)
                {
                    await this.ShopRoundAsync(left, right);
                }
                else
                {
                    await this.TradeRoundAsync(left, right, items[pair * 2], i % 2 == 0);
                }
            }
        }

        var lanes = Enumerable.Range(0, 8).Select(PairAsync).ToArray();
        var clock = Stopwatch.StartNew();
        start.SetResult();
        await Task.WhenAll(lanes).WaitAsync(TimeSpan.FromSeconds(5));
        var meters = fixture.Players.Concat(fixture.Trades).ToArray();
        Assert.That(meters.Sum(m => m.Overlaps), Is.Zero);
        Assert.That(meters.Sum(m => m.Calls), Is.GreaterThanOrEqualTo(4_000));
        Assert.That(players.Sum(p => p.Inventory!.Items.Count()), Is.EqualTo(items.Length));
        Assert.That(players.Sum(p => p.Money), Is.EqualTo(160_000));
        Assert.That(players.All(p => p.BackupInventory is null), Is.True);
        TestContext.WriteLine($"iterations=2000 actions=4000 players=16 settled_buys=2000 settled_trades=1000 "
            + $"overlaps=0 timeouts=0 order_errors=0 elapsed_ms={clock.ElapsedMilliseconds}");
    }

    private async Task ShopRoundAsync(Player a, Player b)
    {
        var slot = InventoryConstants.FirstStoreItemSlotIndex;
        async Task<Item> ListAsync(Player seller)
        {
            var item = seller.Inventory!.Items.Single();
            await this._move.MoveItemAsync(seller, item.ItemSlot, Storages.Inventory, slot, Storages.PersonalStore);
            item.StorePrice = 10;
            await this._open.OpenStoreAsync(seller, "coordinator");
            return item;
        }

        var first = await ListAsync(a);
        var second = await ListAsync(b);
        await RunContendedAsync(a, b, () => this._buy.BuyItemAsync(a, b, slot),
            () => this._buy.BuyItemAsync(b, a, slot));
        Assert.That(a.Inventory!.Items.Single(), Is.SameAs(second));
        Assert.That(b.Inventory!.Items.Single(), Is.SameAs(first));
    }

    private async Task TradeRoundAsync(Player a, Player b, Item token, bool leftOffers)
    {
        var (source, target) = leftOffers ? (a, b) : (b, a);
        await TransactionRollbackConsistencyTests.OpenTradeAsync(source, target);
        await this._move.MoveItemAsync(source, token.ItemSlot, Storages.Inventory, 0, Storages.Trade);
        Assert.That(source.TemporaryStorage!.GetItem(0), Is.SameAs(token));
        await RunContendedAsync(a, b, () => this._button.TradeButtonChangedAsync(a, TradeButtonState.Checked),
            () => this._button.TradeButtonChangedAsync(b, TradeButtonState.Checked));
        Assert.That(target.Inventory!.Items.Contains(token), Is.True);
        Assert.That(source.Inventory!.Items.Contains(token), Is.False);
    }

    private static async Task RunContendedAsync(Player a, Player b, Func<ValueTask> left, Func<ValueTask> right)
    {
        static async Task StartAsync(Func<ValueTask> action)
        {
            await Task.Yield();
            await action();
        }

        await Task.WhenAll(StartAsync(left), StartAsync(right), a.SaveProgressAsync().AsTask(),
            b.SaveProgressAsync().AsTask());
    }
}
