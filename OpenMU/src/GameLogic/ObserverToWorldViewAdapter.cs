// <copyright file="ObserverToWorldViewAdapter.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Entry: a FIFO applies a complete observer delta, including both directions of each subscription.
// Clear is a generation barrier. No map/collection lock spans a target callback or packet write.
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;

/// <summary>Adapts atomic map scope changes to the recipient's protocol and observable edges.</summary>
public sealed class ObserverToWorldViewAdapter : AsyncDisposable, IBucketMapObserver
{
    private readonly Dictionary<ILocateable, GameMap?> _observingObjects = new(ReferenceEqualityComparer.Instance);
    private readonly IWorldObserver _adaptee;
    private readonly ScopeMailbox _mailbox;
    private readonly ScopeViewDelta _delta = new();

    /// <summary>Initializes the recipient and the distance covered by its observed buckets.</summary>
    public ObserverToWorldViewAdapter(IWorldObserver adaptee, int infoRange)
    {
        this._adaptee = adaptee;
        this.InfoRange = infoRange;
        this._mailbox = new(this, adaptee);
    }

    /// <inheritdoc/>
    public int InfoRange { get; }

    /// <inheritdoc/>
    public IList<Bucket<ILocateable>> ObservingBuckets { get; } = new ObservedBucketList();

    /// <inheritdoc/>
    public ValueTask LocateableAddedAsync(ILocateable item)
        => this._mailbox.Submit(new([], ScopeSingleton<ILocateable>.Of(item), Fresh: true));

    /// <inheritdoc/>
    public ValueTask LocateableRemovedAsync(ILocateable item)
        => this._mailbox.Submit(new(ScopeSingleton<ILocateable>.Of(item), []));

    /// <inheritdoc/>
    public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> oldObjects)
        => this._mailbox.Submit(new(Snapshot(oldObjects), []));

    /// <inheritdoc/>
    public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> newObjects)
        => this._mailbox.Submit(new([], Snapshot(newObjects)));

    internal ValueTask ClearObservingObjectsListAsync() => this._mailbox.Submit(new([], [], Clear: true));

    internal async ValueTask DeliverAsync(ScopeNotice notice)
    {
        if (notice.Clear)
        {
            await this.ClearEdgesAsync().ConfigureAwait(false);
            return;
        }

        if (this.IsDisposed || this.IsDisposing)
        {
            return;
        }

        // The mailbox is the sole writer: this non-awaiting section commits both halves together.
        try
        {
            this.CollectDepartures(notice);
            this.CollectArrivals(notice);
            await this._delta.SyncEdgesAsync(this._adaptee).ConfigureAwait(false);
            if (!notice.Silent && this.OnMap(notice.Map))
            {
                await this._delta.PublishAsync(this._adaptee, notice.Fresh).ConfigureAwait(false);
            }
        }
        finally
        {
            this._delta.Reset();
        }
    }

    /// <inheritdoc/>
    protected override async ValueTask DisposeAsyncCore()
    {
        this.ObservingBuckets.Clear();
        await this.ClearObservingObjectsListAsync().ConfigureAwait(false);
        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    private static IReadOnlyList<ILocateable> Snapshot(IEnumerable<ILocateable> source)
        => source as ILocateable[] ?? source.ToArray();

    private bool OnMap(GameMap? map)
        => map is null || this._adaptee is not Player p || ReferenceEquals(p.CurrentMap, map);

    private void CollectDepartures(ScopeNotice notice)
    {
        for (int i = 0; i < notice.Left.Count; i++)
        {
            var item = notice.Left[i];
            if (ReferenceEquals(item, this._adaptee) || !this._observingObjects.TryGetValue(item, out var knownMap))
            {
                continue;
            }

            if ((notice.Map is null || knownMap == notice.Map) && this._observingObjects.Remove(item))
            {
                this._delta.Remove(item);
            }
        }
    }

    private void CollectArrivals(ScopeNotice notice)
    {
        if (!this.OnMap(notice.Map))
        {
            return;
        }

        for (int i = 0; i < notice.Entered.Count; i++)
        {
            var item = notice.Entered[i];
            bool self = ReferenceEquals(item, this._adaptee);
            if (!item.IsActive() || (!self && item is Player { IsInvisible: true }))
            {
                continue;
            }

            if (this._observingObjects.TryAdd(item, notice.Map))
            {
                this._delta.Add(item);
            }
        }
    }

    private async ValueTask ClearEdgesAsync()
    {
        foreach (var item in this._observingObjects.Keys)
        {
            if (item is not IObservable target || ReferenceEquals(item, this._adaptee))
            {
                continue;
            }

            try
            {
                await target.RemoveObserverAsync(this._adaptee).ConfigureAwait(false);
            }
            catch (ObjectDisposedException)
            {
                // Disposed targets already released their observers.
            }
        }

        // The self reverse edge spans map changes; the client still needs a fresh self row on re-entry.
        this._observingObjects.Clear();
        if (this.IsDisposing && this._adaptee is IObservable self)
        {
            await self.RemoveObserverAsync(this._adaptee).ConfigureAwait(false);
        }
    }
}
