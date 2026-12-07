// 职责：独立记录物品身份、收支与格子占用，不读取服务器结果来修正期望值。
// 入口：随机经济序列；不变量：铸造/销毁均有对应凭证，先预测再校验。
namespace MUnique.OpenMU.Tests.Economy;

using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Persistence;

internal sealed class EconomyLedger(Player[] players, EconomyFixture fixture)
{
    private readonly Dictionary<Item, Record> _entries = new(ReferenceEqualityComparer.Instance);
    private readonly HashSet<Guid> _ids = [];
    private readonly Dictionary<Guid, (Item Item, Record Last, bool ConsumedIngredient)> _retired = [];
    private int _initialCount;
    private readonly long[] _wallet = new long[players.Length];
    private readonly long[] _vault = new long[players.Length];
    private long _zen;
    private long _fees;
    private int _initialUnits;
    private int _materialBurns;

    internal sealed record Record(int Owner, Storages Place, byte Level, double Durability,
        int Sockets, ItemOptionLink? Option, int OptionLevel, int Index, int Units);

    internal Record Entry(Item item) => this._entries[item];

    internal void Endow(int owner, int zen)
    {
        this._zen += zen;
        this._wallet[owner] = zen;
        players[owner].Money = zen;
    }

    internal void Register(Item item, int owner, Storages place, int units = 1, bool initial = true)
    {
        Assert.That(item.GetId(), Is.Not.EqualTo(Guid.Empty));
        Assert.That(this._ids.Add(item.GetId()), Is.True, "reused item id");
        var link = item.ItemOptions.SingleOrDefault();
        this._entries.Add(item, new Record(owner, place, item.Level, item.Durability, item.SocketCount,
            link, link?.Level ?? 0, link?.Index ?? 0, units));
        if (initial)
        {
            this._initialUnits += units;
            this._initialCount++;
        }
    }

    internal void Relocate(Item item, int owner, Storages place)
        => this._entries[item] = this.Entry(item) with { Owner = owner, Place = place };

    internal void Upgrade(Item gear)
    {
        var current = this.Entry(gear);
        this._entries[gear] = current with { Level = (byte)((current.Level + 1) % 16), Durability = 21,
            Sockets = 3, OptionLevel = 4, Index = 2 };
    }

    internal void Retire(Item item, bool material)
    {
        var record = this.Entry(item);
        this._entries.Remove(item);
        this._retired.Add(item.GetId(), (item, record, material));
        if (material)
        {
            this._materialBurns += record.Units;
        }
    }

    internal void Pay(int owner, int amount)
    {
        this._wallet[owner] -= amount;
        this._fees += amount;
    }

    internal void Transfer(int from, int to, int price)
    {
        this._wallet[from] -= price;
        this._wallet[to] += price;
    }

    internal void Deposit(int owner, int value)
    {
        this._wallet[owner] -= value;
        this._vault[owner] += value;
    }

    internal long InVault(int owner) => this._vault[owner];

    internal Item[] At(int owner, Storages place) => this._entries
        .Where(kv => kv.Value.Owner == owner && kv.Value.Place == place).Select(kv => kv.Key).ToArray();

    internal void Verify()
    {
        var seen = new HashSet<Item>(ReferenceEqualityComparer.Instance);
        long cash = 0;
        for (int i = 0; i < players.Length; i++)
        {
            var player = players[i];
            var bank = player.Vault?.ItemStorage.Money ?? 0;
            Assert.That(player.Money, Is.InRange(0, player.GameContext.Configuration.MaximumInventoryMoney));
            Assert.That((player.Money, bank), Is.EqualTo(((int)this._wallet[i], (int)this._vault[i])));
            cash += (long)player.Money + bank;
            this.VerifyStorage(player.Inventory, i, Storages.Inventory, InventoryConstants.EquippableSlotsCount, seen);
            this.VerifyStorage(player.TemporaryStorage, i, Storages.ChaosMachine, 0, seen);
            this.VerifyStorage(player.ShopStorage, i, Storages.PersonalStore,
                InventoryConstants.FirstStoreItemSlotIndex, seen);
            this.VerifyStorage(player.Vault, i, Storages.Vault, 0, seen);
            var owners = fixture.Players[i].Attached.OfType<Item>().ToHashSet(ReferenceEqualityComparer.Instance);
            var expected = this._entries.Where(kv => kv.Value.Owner == i).Select(kv => kv.Key);
            Assert.That(owners.SetEquals(expected), Is.True, $"tracked ownership for player {i}");
        }

        Assert.That(seen.Count, Is.EqualTo(this._entries.Count));
        Assert.That(this._ids.Count, Is.EqualTo(seen.Count + this._retired.Count));
        Assert.That(this._retired.Values.Any(t => seen.Contains(t.Item)), Is.False);
        Assert.That(this._entries.Values.Sum(r => r.Units) + this._materialBurns, Is.EqualTo(this._initialUnits));
        Assert.That(cash + this._fees, Is.EqualTo(this._zen));
    }

    internal void VerifyFinalCardinality()
    {
        this.Verify();
        var consumed = this._retired.Values.Count(t => t.ConsumedIngredient);
        Assert.That(this._entries.Count + consumed, Is.EqualTo(this._initialCount));
    }

    internal string Summary => $"initial_units={this._initialUnits} consumed={this._materialBurns} "
        + $"issued_ids={this._ids.Count} active_ids={this._entries.Count} retired_ids={this._retired.Count} "
        + $"initial_zen={this._zen} fees={this._fees}";

    private void VerifyStorage(IStorage? storage, int owner, Storages place, int start, HashSet<Item> seen)
    {
        var cells = new HashSet<int>();
        foreach (var item in storage?.Items ?? [])
        {
            Assert.That(seen.Add(item), Is.True, "duplicate storage identity");
            var r = this.Entry(item);
            Assert.That((r.Owner, r.Place), Is.EqualTo((owner, place)));
            Assert.That((item.Level, item.Durability, item.SocketCount),
                Is.EqualTo((r.Level, r.Durability, r.Sockets)));
            var option = item.ItemOptions.SingleOrDefault();
            Assert.That(option, Is.SameAs(r.Option));
            Assert.That((option?.Level ?? 0, option?.Index ?? 0), Is.EqualTo((r.OptionLevel, r.Index)));
            MarkCells(item, storage!, start, cells);
        }
    }

    private static void MarkCells(Item item, IStorage storage, int start, HashSet<int> cells)
    {
        var top = item.ItemSlot - start;
        var def = item.Definition!;
        Assert.That(top, Is.GreaterThanOrEqualTo(0));
        Assert.That((top % 8) + def.Width, Is.LessThanOrEqualTo(8));
        var end = item.ItemSlot + ((def.Height - 1) * 8) + def.Width - 1;
        Assert.That(end <= byte.MaxValue && storage.ContainsSlot((byte)end), Is.True, "past end of storage");
        for (var row = 0; row < def.Height; row++)
        {
            for (var col = 0; col < def.Width; col++)
            {
                Assert.That(cells.Add(top + (row * 8) + col), Is.True, "overlapping grid cell");
            }
        }
    }
}
