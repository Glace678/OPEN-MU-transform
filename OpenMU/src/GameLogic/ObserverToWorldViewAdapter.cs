// <copyright file="ObserverToWorldViewAdapter.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Diagnostics;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using Nito.AsyncEx;

/// <summary>
/// Adapts the incoming calls from the <see cref="IBucketMapObserver"/> to the available view plugins.
/// </summary>
public sealed class ObserverToWorldViewAdapter : AsyncDisposable, IBucketMapObserver
{
    private readonly AsyncReaderWriterLock _observingLock = new();
    private readonly ISet<IObservable> _observingObjects = new HashSet<IObservable>();
    private readonly IWorldObserver _adaptee;

    /// <summary>
    /// Initializes a new instance of the <see cref="ObserverToWorldViewAdapter" /> class.
    /// </summary>
    /// <param name="adaptee">The adaptee.</param>
    /// <param name="infoRange">The information range.</param>
    public ObserverToWorldViewAdapter(IWorldObserver adaptee, int infoRange)
    {
        this._adaptee = adaptee;
        this.InfoRange = infoRange;
    }

    /// <inheritdoc/>
    public int InfoRange { get; }

    /// <inheritdoc/>
    public IList<Bucket<ILocateable>> ObservingBuckets { get; } = new ObservedBucketList();

    /// <inheritdoc/>
    public async ValueTask LocateableAddedAsync(ILocateable item)
    {
        if (this.IsDisposed || this.IsDisposing)
        {
            return;
        }

        if (!item.IsActive())
        {
            return;
        }

        bool shouldObserve = false;
        IObservable? observableToSubscribe = null;
        using (await this._observingLock.WriterLockAsync().ConfigureAwait(false))
        {
            if (this.IsDisposed || this.IsDisposing)
            {
                return;
            }

            if (item is IObservable observable and not Player { IsInvisible: true })
            {
                if (!this._observingObjects.Add(observable))
                {
                    return;
                }

                observableToSubscribe = observable;
            }

            shouldObserve = true;
        }

        if (!shouldObserve)
        {
            return;
        }

        if (observableToSubscribe is not null)
        {
            await this.SyncObserverAsync(observableToSubscribe).ConfigureAwait(false);
        }

        if (item is Player { IsInvisible: false } player)
        {
            await this._adaptee.InvokeViewPlugInAsync<INewPlayersInScopePlugIn>(p => p.NewPlayersInScopeAsync(
                player.GetAsEnumerable())).ConfigureAwait(false);
        }
        else if (item is NonPlayerCharacter npc)
        {
            await this._adaptee.InvokeViewPlugInAsync<INewNpcsInScopePlugIn>(p => p.NewNpcsInScopeAsync(
                npc.GetAsEnumerable())).ConfigureAwait(false);
        }
        else if (item is DroppedItem droppedItem)
        {
            await this._adaptee.InvokeViewPlugInAsync<IShowDroppedItemsPlugIn>(p => p.ShowDroppedItemsAsync(
                droppedItem.GetAsEnumerable(), true)).ConfigureAwait(false);
        }
        else if (item is DroppedMoney droppedMoney)
        {
            await this._adaptee.InvokeViewPlugInAsync<IShowMoneyDropPlugIn>(p => p.ShowMoneyAsync(droppedMoney.Id, true,
                droppedMoney.Amount, droppedMoney.Position)).ConfigureAwait(false);
        }
        else
        {
            // no action required.
        }

    }

    /// <inheritdoc/>
    public async ValueTask LocateableRemovedAsync(ILocateable item)
    {
        if (this.IsDisposed || this.IsDisposing)
        {
            return;
        }

        if (Equals(item, this._adaptee))
        {
            return; // we are always observing ourselves
        }

        IObservable? observableToUnsubscribe = null;
        using (await this._observingLock.WriterLockAsync().ConfigureAwait(false))
        {
            if (this.IsDisposed || this.IsDisposing)
            {
                return;
            }

            if (item is IObservable observable && this._observingObjects.Remove(observable))
            {
                observableToUnsubscribe = observable;
            }
        }

        if (observableToUnsubscribe is not null)
        {
            await this.SyncObserverAsync(observableToUnsubscribe).ConfigureAwait(false);
        }

        if (item is DroppedItem || item is DroppedMoney)
        {
            await this._adaptee.InvokeViewPlugInAsync<IDroppedItemsDisappearedPlugIn>(
                p => p.DroppedItemsDisappearedAsync(item.GetAsEnumerable().Select(i => i.Id))).ConfigureAwait(false);
        }
        else if (item.IsActive())
        {
            await this._adaptee.InvokeViewPlugInAsync<IObjectsOutOfScopePlugIn>(p => p.ObjectsOutOfScopeAsync(
                item.GetAsEnumerable())).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public async ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> oldObjects)
    {
        if (this.IsDisposed || this.IsDisposing)
        {
            return;
        }

        List<ILocateable> oldItems;
        using (await this._observingLock.WriterLockAsync().ConfigureAwait(false))
        {
            if (this.IsDisposed || this.IsDisposing)
            {
                return;
            }

            oldItems = oldObjects.Where(o => !ReferenceEquals(o, this._adaptee)).ToList();
            oldItems
                .OfType<IObservable>()
                .ForEach(item => this._observingObjects.Remove(item));
        }

        await oldItems
            .OfType<IObservable>()
            .ForEachAsync(this.SyncObserverAsync)
            .ConfigureAwait(false);

        if (this._adaptee is IHasBucketInformation { NewBucket: null })
        {
            // adaptee (player) left the map or disconnected; it's not required to update the view
        }
        else
        {
            var droppedItems = oldItems.Where(item => item is DroppedItem || item is DroppedMoney).ToList();
            var nonItems = oldItems.Except(droppedItems).WhereActive().ToList();
            if (nonItems.Count > 0)
            {
                await this._adaptee.InvokeViewPlugInAsync<IObjectsOutOfScopePlugIn>(p => p.ObjectsOutOfScopeAsync(
                    nonItems)).ConfigureAwait(false);
            }

            if (droppedItems.Count > 0)
            {
                await this._adaptee.InvokeViewPlugInAsync<IDroppedItemsDisappearedPlugIn>(
                    p => p.DroppedItemsDisappearedAsync(droppedItems.Select(item => item.Id))).ConfigureAwait(false);
            }
        }
    }

    /// <inheritdoc/>
    public async ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> newObjects)
    {
        if (this.IsDisposed || this.IsDisposing)
        {
            return;
        }

        IEnumerable<IObservable> newItems;
        using (await this._observingLock.WriterLockAsync())
        {
            if (this.IsDisposed || this.IsDisposing) { return; }
            newItems = newObjects.Where(item => item.IsActive() && item is not Player { IsInvisible: true })
                .OfType<IObservable>().Where(item => !this._observingObjects.Contains(item)).ToList();
            newItems.ForEach(item => this._observingObjects.Add(item));
        }

        await newItems.ForEachAsync(this.SyncObserverAsync).ConfigureAwait(false);

        var players = newItems.OfType<Player>().WhereActive().WhereNotInvisible();
        if (players.Any())
        {
            await this._adaptee.InvokeViewPlugInAsync<INewPlayersInScopePlugIn>(p => p.NewPlayersInScopeAsync(players,
                false)).ConfigureAwait(false);
        }

        var npcs = newItems.OfType<NonPlayerCharacter>().WhereActive();

        if (npcs.Any())
        {
            await this._adaptee.InvokeViewPlugInAsync<INewNpcsInScopePlugIn>(p => p.NewNpcsInScopeAsync(npcs, false)).ConfigureAwait(false);
        }

        var droppedItems = newObjects.OfType<DroppedItem>();
        if (droppedItems.Any())
        {
            await this._adaptee.InvokeViewPlugInAsync<IShowDroppedItemsPlugIn>(p => p.ShowDroppedItemsAsync(
                droppedItems, false)).ConfigureAwait(false);
        }

        var droppedMoney = newObjects.OfType<DroppedMoney>();
        foreach (var money in droppedMoney)
        {
            await this._adaptee.InvokeViewPlugInAsync<IShowMoneyDropPlugIn>(p => p.ShowMoneyAsync(money.Id, false,
                money.Amount, money.Position)).ConfigureAwait(false);
        }


    }

    /// <summary>
    /// Clears the observing object list.
    /// </summary>
    internal async ValueTask ClearObservingObjectsListAsync()
    {
        List<IObservable> previousObservables;
        using (await this._observingLock.WriterLockAsync().ConfigureAwait(false))
        {
            if (this._observingObjects.Count == 0)
            {
                return;
            }

            previousObservables = this._observingObjects.ToList();
            this._observingObjects.Clear();
        }

        foreach (var observable in previousObservables)
        {
            if (!Equals(observable, this._adaptee))
            {
                try
                {
                    await this.SyncObserverAsync(observable).ConfigureAwait(false);
                }
                catch (ObjectDisposedException)
                {
                }
            }
        }
    }

    /// <inheritdoc/>
    protected override async ValueTask DisposeAsyncCore()
    {
        if (this.ObservingBuckets.Count > 0)
        {
            Debug.Fail($"ObservingBuckets not empty when this instance is disposed. Count: {this.ObservingBuckets.Count}. Maybe observer wasn't correctly removed from the game map.");
            this.ObservingBuckets.Clear();
        }

        await this.ClearObservingObjectsListAsync().ConfigureAwait(false);

        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    // Never nest our observer lock with the target's lock. A clear/dispose outside the FIFO
    // can interleave with an add: repair the reverse edge if its desired state changed.
    private async ValueTask SyncObserverAsync(IObservable target)
    {
        while (true)
        {
            bool desired;
            using (await this._observingLock.ReaderLockAsync().ConfigureAwait(false))
            {
                desired = this._observingObjects.Contains(target);
            }

            if (desired)
            {
                await target.AddObserverAsync(this._adaptee).ConfigureAwait(false);
            }
            else
            {
                await target.RemoveObserverAsync(this._adaptee).ConfigureAwait(false);
            }

            using (await this._observingLock.ReaderLockAsync().ConfigureAwait(false))
            {
                if (desired == this._observingObjects.Contains(target))
                {
                    return;
                }
            }
        }
    }
}
