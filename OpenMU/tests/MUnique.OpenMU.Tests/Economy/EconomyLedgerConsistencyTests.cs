// 职责：固定种子的五万次领域操作与外部账本对账。
// 入口：NUnit；下游：真实玩家、库存、商店、交易、合成、宝石和仓库入口。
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

[TestFixture]
public class EconomyLedgerConsistencyTests
{
    private const int Rounds = 50_240;
    private const int Seed = 0x41072;
    private readonly Random _random = new(Seed);
    private readonly MoveItemAction _move = new();
    private readonly ItemCraftAction _craft = new();
    private readonly ItemStackAction _stack = new();
    private readonly Item[] _tokens = new Item[4];
    private readonly int[] _counts = new int[10];
    private readonly ItemDefinition _single = new() { Width = 1, Height = 1 };
    private readonly ItemDefinition _bundle = new() { Width = 1, Height = 1 };
    private Player[] _players = null!;
    private EconomyLedger _ledger = null!;

    [Test]
    public async Task FiftyThousandOperationsAsync()
    {
        var fixture = new EconomyFixture();
        this._players = await fixture.CreateAsync(20);
        this._ledger = new EconomyLedger(this._players, fixture);
        await this.SeedPlayersAsync();
        this._ledger.Verify();
        for (var round = 0; round < Rounds; round++)
        {
            var owner = this._random.Next(20);
            var save = round % 71 == 0
                ? Task.Run(async () => await this._players[owner].SaveProgressAsync())
                : Task.FromResult(true);
            await this.StepAsync(owner);
            Assert.That(await save, Is.True);
            if (round % 241 == 0)
            {
                this._ledger.Verify();
            }
        }

        // Redeem any outstanding bundle so the closing count can also be compared as physical instances.
        var redemptions = 0;
        foreach (var id in new[] { 18, 19 })
        {
            if (this._ledger.At(id, Storages.Inventory).Length == 1)
            {
                await this.JewelsAsync(id, true);
                redemptions++;
            }
        }

        this._ledger.VerifyFinalCardinality();
        Assert.That(fixture.Players.Sum(m => m.Overlaps), Is.Zero);
        Assert.That(this._counts, Has.All.GreaterThan(0));
        Assert.That(this._counts.Sum(), Is.EqualTo(Rounds));
        TestContext.WriteLine($"seed={Seed} operations={Rounds} players=20 final_unbundles={redemptions} "
            + this._ledger.Summary);
        var counts = string.Join(',', this._counts);
        TestContext.WriteLine($"move,buy,trade,cancel,craft_ok,craft_fail,vault,jewels,save,rejected_jewels={counts}");
    }

    private async Task SeedPlayersAsync()
    {
        var cfg = Mock.Get(this._players[0].GameContext.Configuration);
        cfg.SetupGet(c => c.JewelMixes).Returns(new List<JewelMix>
            { new() { Number = 1, SingleJewel = this._single, MixedJewel = this._bundle } });
        var map = await this._players[0].GameContext.GetMapAsync(0);
        for (var i = 0; i < 20; i++)
        {
            var p = this._players[i];
            this._ledger.Endow(i, i >= 18 ? 1_500_000_000 : 1_000_000);
            if (i < 8 && i % 2 == 0)
            {
                this._tokens[i / 2] = await this.AddAsync(i, 28, 2, 2);
            }
            else if (i is >= 8 and < 14)
            {
                await this.SeedCrafterAsync(i);
            }
            else if (i is >= 14 and < 18)
            {
                p.Vault = new Storage(InventoryConstants.WarehouseSize, p.PersistenceContext.CreateNew<ItemStorage>());
                await OpenWindowAsync(p, NpcWindow.VaultStorage);
                await this.AddAsync(i, 28, 2, 2);
            }
            else if (i >= 18)
            {
                p.CurrentMap = map;
                await OpenWindowAsync(p, NpcWindow.Lahap);
                for (byte slot = 20; slot < 30; slot++)
                {
                    await this.AddAsync(i, slot, 1, 1, this._single);
                }
            }
        }
    }

    private async Task SeedCrafterAsync(int i)
    {
        var player = this._players[i];
        await SyntheticRecipe.OpenAsync(player);
        var gear = EconomyFixture.NewItem(player);
        gear.SocketCount = 1;
        gear.ItemOptions.Add(player.PersistenceContext.CreateNew<ItemOptionLink>());
        Assert.That(await player.TemporaryStorage!.AddItemAsync(0, gear), Is.True);
        this._ledger.Register(gear, i, Storages.ChaosMachine);
        for (byte slot = 20; slot < 26; slot++)
        {
            await this.AddAsync(i, slot, 1, 1);
        }
    }

    private async Task<Item> AddAsync(int owner, byte slot, byte width, byte height, ItemDefinition? def = null)
    {
        var p = this._players[owner];
        var item = EconomyFixture.NewItem(p, def ?? new ItemDefinition { Width = width, Height = height });
        Assert.That(await p.Inventory!.AddItemAsync(slot, item), Is.True);
        this._ledger.Register(item, owner, Storages.Inventory);
        return item;
    }

    private static async Task OpenWindowAsync(Player p, NpcWindow window)
    {
        p.OpenedNpc = new NonPlayerCharacter(null!, new MonsterDefinition { NpcWindow = window }, null!);
        Assert.That(await p.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened), Is.True);
    }

    private async Task StepAsync(int owner)
    {
        if (this._random.Next(5) == 0)
        {
            Assert.That(await this._players[owner].SaveProgressAsync(), Is.True);
            this._counts[8]++;
            return;
        }

        if (owner < 8)
        {
            await this.CommerceAsync(owner / 2);
        }
        else if (owner < 14)
        {
            await this.CraftAsync(owner);
        }
        else if (owner < 18)
        {
            await this.VaultAsync(owner);
        }
        else
        {
            await this.JewelsAsync(owner);
        }
    }

    private async Task CommerceAsync(int pair)
    {
        var token = this._tokens[pair];
        var sellerId = this._ledger.Entry(token).Owner;
        var buyerId = sellerId ^ 1;
        var seller = this._players[sellerId];
        var buyer = this._players[buyerId];
        var kind = this._random.Next(10);
        if (kind < 6)
        {
            byte target = (byte)(token.ItemSlot == 28 ? 48 : 28);
            await this._move.MoveItemAsync(seller, token.ItemSlot, Storages.Inventory, target, Storages.Inventory);
            Assert.That(seller.Inventory!.GetItem(target), Is.SameAs(token));
            this._counts[0]++;
            return;
        }

        var price = this._random.Next(1, 124);
        if (kind < 8)
        {
            var shop = InventoryConstants.FirstStoreItemSlotIndex;
            await this._move.MoveItemAsync(seller, token.ItemSlot, Storages.Inventory, shop, Storages.PersonalStore);
            token.StorePrice = price;
            await new OpenStoreAction().OpenStoreAsync(seller, "ledger");
            await new BuyRequestAction().BuyItemAsync(buyer, seller, shop);
            this._counts[1]++;
        }
        else
        {
            await TransactionRollbackConsistencyTests.OpenTradeAsync(seller, buyer);
            await this._move.MoveItemAsync(seller, token.ItemSlot, Storages.Inventory, 0, Storages.Trade);
            await new TradeMoneyAction().TradeMoneyAsync(buyer, (uint)price);
            if (kind == 9)
            {
                await new TradeCancelAction().CancelTradeAsync(buyer);
                this._counts[3]++;
                return;
            }

            await TransactionRollbackConsistencyTests.ConfirmAsync(seller, buyer);
            this._counts[2]++;
        }

        this._ledger.Transfer(buyerId, sellerId, price);
        this._ledger.Relocate(token, buyerId, Storages.Inventory);
    }

    private async Task CraftAsync(int owner)
    {
        var p = this._players[owner];
        var material = this._ledger.At(owner, Storages.Inventory).FirstOrDefault();
        if (material is not null && !this._ledger.At(owner, Storages.ChaosMachine).Any(i => i.ItemSlot == 3))
        {
            await this._move.MoveItemAsync(p, material.ItemSlot, Storages.Inventory, 3, Storages.ChaosMachine);
            this._ledger.Relocate(material, owner, Storages.ChaosMachine);
        }

        var mode = this._random.Next(2);
        var gear = this._ledger.At(owner, Storages.ChaosMachine).Single(i => i.ItemSlot == 0);
        await this._craft.MixItemsAsync(p, SyntheticRecipe.Number, (byte)mode);
        if (mode == 0)
        {
            this._ledger.Upgrade(gear);
            this._ledger.Pay(owner, SyntheticRecipe.Fee);
            var consumed = this._ledger.At(owner, Storages.ChaosMachine)
                .SingleOrDefault(i => !ReferenceEquals(i, gear));
            if (consumed is not null)
            {
                this._ledger.Retire(consumed, true);
            }
        }

        this._counts[4 + mode]++;
    }

    private async Task VaultAsync(int owner)
    {
        var p = this._players[owner];
        if (this._random.Next(2) == 0)
        {
            var item = this._ledger.At(owner, Storages.Inventory)
                .Concat(this._ledger.At(owner, Storages.Vault)).Single();
            var source = this._ledger.Entry(item).Place;
            var target = source == Storages.Vault ? Storages.Inventory : Storages.Vault;
            byte to = (byte)(target == Storages.Inventory ? 28 : 0);
            await this._move.MoveItemAsync(p, item.ItemSlot, source, to, target);
            this._ledger.Relocate(item, owner, target);
        }
        else
        {
            var value = this._random.Next(1, 53);
            bool deposit = this._ledger.InVault(owner) < value || this._random.Next(2) == 0;
            Assert.That(deposit ? p.TryDepositVaultMoney(value) : p.TryTakeVaultMoney(value), Is.True);
            this._ledger.Deposit(owner, deposit ? value : -value);
        }

        this._counts[6]++;
    }

    private async Task JewelsAsync(int owner, bool normalize = false)
    {
        var p = this._players[owner];
        var inputs = this._ledger.At(owner, Storages.Inventory);
        var bundled = inputs.Length == 1;
        if (!normalize && this._counts[7] > 1_000)
        {
            // A malformed size must not alter any item or balance, even when funds are sufficient.
            await this._stack.StackItemsAsync(p, 1, 11);
            this._counts[9]++;
            return;
        }

        if (bundled)
        {
            await this._stack.UnstackItemsAsync(p, 1, inputs[0].ItemSlot);
        }
        else
        {
            await this._stack.StackItemsAsync(p, 1, 10);
        }

        var outputs = p.Inventory!.Items.ToArray();
        Assert.That(outputs, Has.Length.EqualTo(bundled ? 10 : 1));
        Assert.That(outputs.Select(i => i.Definition!), Has.All.SameAs(bundled ? this._single : this._bundle));
        Assert.That(outputs.All(i => i.Level == 0 && i.Durability == 1 && i.SocketCount == 0
            && i.ItemOptions.Count == 0), Is.True);
        foreach (var input in inputs)
        {
            this._ledger.Retire(input, false);
        }

        foreach (var newItem in outputs)
        {
            this._ledger.Register(newItem, owner, Storages.Inventory, bundled ? 1 : 10, false);
        }

        this._ledger.Pay(owner, bundled ? 1_000_000 : 500_000);
        if (!normalize)
        {
            this._counts[7]++;
        }
    }
}
