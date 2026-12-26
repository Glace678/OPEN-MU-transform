// Recipient-owned scratch. Entries stay alive through every awaited plug-in and are cleared before the next delivery.
namespace MUnique.OpenMU.GameLogic.Views.World;

using MUnique.OpenMU.GameLogic.NPC;

internal sealed class ScopeViewDelta
{
    internal const int MaxRetainedScratchCapacity = 128;
    internal const int DefaultRetainedScratchCapacity = 32;

    private readonly List<IObservable> _subscribe = [];
    private readonly List<IObservable> _unsubscribe = [];
    private readonly List<ILocateable> _disposedArrivals = [];
    private readonly List<ILocateable> _left = [];
    private readonly List<ushort> _dropIds = [];
    private readonly List<Player> _players = [];
    private readonly List<NonPlayerCharacter> _npcs = [];
    private readonly List<DroppedItem> _items = [];
    private readonly List<DroppedMoney> _money = [];
    private Dictionary<ILocateable, bool>? _changes;
    private int _peakChangesCount;
    private bool _hasDirectChanges;

    internal bool HasChanges => this._hasDirectChanges || this._changes is { Count: > 0 };

    internal void Add(ILocateable item, bool coalesce = false)
    {
        if (!coalesce)
        {
            this._hasDirectChanges = true;
            this.MaterializeAdd(item);
            return;
        }

        var changes = this._changes ??= new(ReferenceEqualityComparer.Instance);
        if (changes.TryGetValue(item, out bool added) && !added)
        {
            changes.Remove(item);
            return;
        }

        changes[item] = true;
        this._peakChangesCount = Math.Max(this._peakChangesCount, changes.Count);
    }

    internal void Remove(ILocateable item, bool coalesce = false)
    {
        if (!coalesce)
        {
            this._hasDirectChanges = true;
            this.MaterializeRemove(item);
            return;
        }

        var changes = this._changes ??= new(ReferenceEqualityComparer.Instance);
        if (changes.TryGetValue(item, out bool added) && added)
        {
            changes.Remove(item);
            return;
        }

        changes[item] = false;
        this._peakChangesCount = Math.Max(this._peakChangesCount, changes.Count);
    }

    internal void Materialize()
    {
        if (this._changes is not { Count: > 0 } changes)
        {
            return;
        }

        foreach (var (item, added) in changes)
        {
            if (added)
            {
                this.MaterializeAdd(item);
            }
            else
            {
                this.MaterializeRemove(item);
            }
        }
    }

    internal IReadOnlyList<ILocateable> DisposedArrivals => this._disposedArrivals;

    internal async ValueTask SyncEdgesAsync(IWorldObserver observer)
    {
        foreach (var target in this._unsubscribe)
        {
            try
            {
                await target.RemoveObserverAsync(observer).ConfigureAwait(false);
            }
            catch (ObjectDisposedException)
            {
                // Disposed targets already released their observers.
            }
        }

        foreach (var target in this._subscribe)
        {
            try
            {
                await target.AddObserverAsync(observer).ConfigureAwait(false);
            }
            catch (ObjectDisposedException)
            {
                // Target was disposed between bucket snapshot and delivery.
                this.PruneDisposedArrival(target);
            }
        }
    }

    internal async ValueTask PublishAsync(IWorldObserver observer, bool fresh)
    {
        if (this._left.Count > 0)
        {
            await observer.InvokeAsync<IObjectsOutOfScopePlugIn, IReadOnlyList<ILocateable>>(
                Values(this._left), static (p, items) => p.ObjectsOutOfScopeAsync(items)).ConfigureAwait(false);
        }

        if (this._dropIds.Count > 0)
        {
            await observer.InvokeAsync<IDroppedItemsDisappearedPlugIn, List<ushort>>(
                this._dropIds, static (p, ids) => p.DroppedItemsDisappearedAsync(ids)).ConfigureAwait(false);
        }

        if (this._players.Count > 0)
        {
            await observer.InvokeAsync<INewPlayersInScopePlugIn, (IReadOnlyList<Player>, bool)>(
                (Values(this._players), fresh), static (p, x) => p.NewPlayersInScopeAsync(x.Item1, x.Item2))
                .ConfigureAwait(false);
        }

        if (this._npcs.Count > 0)
        {
            await observer.InvokeAsync<INewNpcsInScopePlugIn, (IReadOnlyList<NonPlayerCharacter>, bool)>(
                (Values(this._npcs), fresh), static (p, x) => p.NewNpcsInScopeAsync(x.Item1, x.Item2))
                .ConfigureAwait(false);
        }

        if (this._items.Count > 0)
        {
            await observer.InvokeAsync<IShowDroppedItemsPlugIn, (IReadOnlyList<DroppedItem>, bool)>(
                (Values(this._items), fresh), static (p, x) => p.ShowDroppedItemsAsync(x.Item1, x.Item2))
                .ConfigureAwait(false);
        }

        foreach (var drop in this._money)
        {
            await observer.InvokeAsync<IShowMoneyDropPlugIn, (DroppedMoney Drop, bool Fresh)>(
                (drop, fresh), static (p, s) => p.ShowMoneyAsync(s.Drop.Id, s.Fresh, s.Drop.Amount, s.Drop.Position))
                .ConfigureAwait(false);
        }
    }

    internal void Reset()
    {
        if (this._changes is { } changes)
        {
            changes.Clear();
            if (this._peakChangesCount > MaxRetainedScratchCapacity)
            {
                changes.TrimExcess(DefaultRetainedScratchCapacity);
                this._peakChangesCount = 0;
            }
        }

        this._hasDirectChanges = false;
        ResetList(this._subscribe);
        ResetList(this._unsubscribe);
        ResetList(this._disposedArrivals);
        ResetList(this._left);
        ResetList(this._dropIds);
        ResetList(this._players);
        ResetList(this._npcs);
        ResetList(this._items);
        ResetList(this._money);
    }

    private static void ResetList<T>(List<T> list)
    {
        list.Clear();
        if (list.Capacity > MaxRetainedScratchCapacity)
        {
            list.Capacity = DefaultRetainedScratchCapacity;
        }
    }

    private void PruneDisposedArrival(IObservable target)
    {
        if (target is ILocateable locateable)
        {
            this._disposedArrivals.Add(locateable);
        }

        switch (target)
        {
            case Player player: this._players.Remove(player); break;
            case NonPlayerCharacter npc: this._npcs.Remove(npc); break;
        }
    }

    private static IReadOnlyList<T> Values<T>(List<T> values) where T : class
        => values.Count == 1 ? ScopeSingleton<T>.Of(values[0]) : values;

    private void MaterializeAdd(ILocateable item)
    {
        if (item is IObservable observable)
        {
            this._subscribe.Add(observable);
        }

        switch (item)
        {
            case Player { IsInvisible: false } player: this._players.Add(player); break;
            case NonPlayerCharacter npc: this._npcs.Add(npc); break;
            case DroppedItem drop: this._items.Add(drop); break;
            case DroppedMoney money: this._money.Add(money); break;
        }
    }

    private void MaterializeRemove(ILocateable item)
    {
        if (item is IObservable observable)
        {
            this._unsubscribe.Add(observable);
        }

        if (item is DroppedItem or DroppedMoney)
        {
            this._dropIds.Add(item.Id);
        }
        else if (item.IsActive())
        {
            this._left.Add(item);
        }
    }
}
