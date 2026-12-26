// 职责：保存配方输入的对象身份、可变属性与临时格子。
// 入口：开始合成；上游：BaseItemCraftingHandler。
// 下游：IContext 与 IStorage；不变量：补偿恢复原链接而非替换代理。
namespace MUnique.OpenMU.GameLogic.PlayerActions.Items;

using System.Threading;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.Persistence;

internal sealed class CraftRollback
{
    private static readonly AsyncLocal<CraftRollback?> Active = new();
    private readonly HashSet<Item> _newItems = new(ReferenceEqualityComparer.Instance);
    private readonly HashSet<ItemOptionLink> _newOptions = new(ReferenceEqualityComparer.Instance);
    private readonly Player _player;
    private readonly ItemState[] _inputs;
    private readonly List<Item> _outputs = new();
    private readonly int _wallet;
    private readonly BackupItemStorage? _backup;
    private int _baseCost;
    private int _tax;

    internal CraftRollback(Player player, IEnumerable<Item> inputs)
    {
        this._player = player;
        this._wallet = player.Money;
        this._backup = player.BackupInventory;
        this._inputs = inputs.Distinct<Item>(ReferenceEqualityComparer.Instance)
            .Select(i => new ItemState(i, player.PersistenceContext)).ToArray();
    }

    internal sealed class AllocationScope(CraftRollback? previous) : IDisposable
    {
        public void Dispose() => Active.Value = previous;
    }

    internal AllocationScope ObserveAllocations()
    {
        var previous = Active.Value;
        Active.Value = this;
        return new AllocationScope(previous);
    }

    internal static T Create<T>(Player player)
        where T : class
    {
        var value = player.PersistenceContext.CreateNew<T>();
        if (Active.Value is not { } journal || !ReferenceEquals(journal._player, player))
        {
            return value;
        }

        if (value is Item item)
        {
            journal._newItems.Add(item);
        }
        else if (value is ItemOptionLink link)
        {
            journal._newOptions.Add(link);
        }

        return value;
    }

    internal void RecordFee(int baseCost)
    {
        this._baseCost = baseCost;
        this._tax = this._wallet - this._player.Money - baseCost;
    }

    internal void RecordOutputs(IEnumerable<Item> results)
        => this._outputs.AddRange(results.Where(r => !this._inputs.Any(i => ReferenceEquals(r, i.Item))));

    internal void RecordDeletion(Item item)
    {
        _ = item;
    }

    internal async ValueTask PlaceOutputsAsync()
    {
        foreach (var item in this._outputs)
        {
            if (!this._player.TemporaryStorage!.Items.Contains(item)
                && !await this._player.TemporaryStorage.AddItemAsync(item).ConfigureAwait(false))
            {
                throw new InvalidOperationException("Craft output does not fit.");
            }
        }
    }

    internal async ValueTask RestoreAsync(CastleSiegeTaxProvider taxProvider)
    {
        var player = this._player;
        var temporaryStorage = player.TemporaryStorage;
        foreach (var output in this._outputs.Concat(this._newItems).Distinct<Item>(ReferenceEqualityComparer.Instance))
        {
            if (output.ItemOptions is { } outputOptions)
            {
                // Deleting an output item recursively detaches its aggregate option links in EF Core;
                // drop them here so the orphan loop below does not delete them a second time.
                this._newOptions.ExceptWith(outputOptions);
            }

            if (temporaryStorage is not null)
            {
                await temporaryStorage.RemoveItemAsync(output).ConfigureAwait(false);
            }
            await player.PersistenceContext.DeleteAsync(output).ConfigureAwait(false);
        }

        foreach (var before in this._inputs)
        {
            await before.RestoreAsync(player, this._newOptions).ConfigureAwait(false);
        }

        foreach (var option in this._newOptions)
        {
            await player.PersistenceContext.DeleteAsync(option).ConfigureAwait(false);
        }

        player.BackupInventory = this._backup;
        player.TryAddMoney(this._baseCost);
        // Both percentage and entry-fee tribute use the same treasury + wallet compensation operation.
        await taxProvider.RevertHuntEntryFeeAsync(player, CastleSiegeTaxProvider.GetContext(player), this._tax)
            .ConfigureAwait(false);
    }

    private sealed class ItemState(Item original, IContext context)
    {
        private readonly Action _restoreTracking = context.CaptureTrackingState(original);
        private readonly byte _slot = original.ItemSlot;
        private readonly byte _level = original.Level;
        private readonly double _durability = original.Durability;
        private readonly bool _skill = original.HasSkill;
        private readonly int _sockets = original.SocketCount;
        private readonly int _experience = original.PetExperience;
        private readonly int _failures = original.JewelUpgradeFailures;
        private readonly int? _price = original.StorePrice;
        private readonly ItemDefinition? _definition = original.Definition;
        private readonly ItemOfItemSet[] _sets = original.ItemSetGroups?.ToArray() ?? [];
        private readonly OptionState[] _options = original.ItemOptions?
            .Select(o => new OptionState(o, context)).ToArray() ?? [];

        internal Item Item { get; } = original;

        internal async ValueTask RestoreAsync(Player player, HashSet<ItemOptionLink> created)
        {
            var item = this.Item;
            item.Level = this._level;
            item.Durability = this._durability;
            item.HasSkill = this._skill;
            item.SocketCount = this._sockets;
            item.PetExperience = this._experience;
            item.JewelUpgradeFailures = this._failures;
            item.StorePrice = this._price;
            item.Definition = this._definition;
            item.ItemSlot = this._slot;
            if (item.ItemSetGroups is { } sets)
            {
                sets.Clear();
                foreach (var set in this._sets)
                {
                    sets.Add(set);
                }
            }

            await this.RestoreOptionsAsync(player.PersistenceContext, created).ConfigureAwait(false);
            this._restoreTracking();
            if (player.TemporaryStorage is { } temporaryStorage
                && !temporaryStorage.Items.Contains(item)
                && !await temporaryStorage.AddItemAsync(this._slot, item).ConfigureAwait(false))
            {
                throw new InvalidOperationException("Craft compensation could not restore the original slot.");
            }
        }

        private async ValueTask RestoreOptionsAsync(IContext context, HashSet<ItemOptionLink> created)
        {
            if (this.Item.ItemOptions is not { } links)
            {
                return;
            }

            foreach (var extra in links.Where(o => !this._options.Any(s => ReferenceEquals(s.Link, o))).ToList())
            {
                links.Remove(extra);
                created.Remove(extra);
                await context.DeleteAsync(extra).ConfigureAwait(false);
            }

            foreach (var saved in this._options)
            {
                if (!links.Contains(saved.Link))
                {
                    links.Add(saved.Link);
                }

                saved.Restore();
            }
        }
    }

    private sealed class OptionState(ItemOptionLink link, IContext context)
    {
        private readonly Action _restoreTracking = context.CaptureTrackingState(link);
        private readonly int _level = link.Level;
        private readonly int _index = link.Index;
        private readonly IncreasableItemOption? _option = link.ItemOption;
        internal ItemOptionLink Link { get; } = link;

        internal void Restore()
        {
            this.Link.Level = this._level;
            this.Link.Index = this._index;
            this.Link.ItemOption = this._option;
            this._restoreTracking();
        }
    }
}
