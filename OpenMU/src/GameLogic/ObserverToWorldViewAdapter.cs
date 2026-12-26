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
    internal const int MaxRetainedObservingCapacity = 128;
    internal const int DefaultRetainedObservingCapacity = 32;

    private readonly Dictionary<ILocateable, Membership> _observingObjects = new(ReferenceEqualityComparer.Instance);
    private readonly IWorldObserver _adaptee;
    private readonly ScopeMailbox _mailbox;
    private readonly ScopeViewDelta _delta = new();
    private ScopeWriteFence? _writeFence;
    private int _peakObservingCount;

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

    internal ScopeMailbox Mailbox => this._mailbox;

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

    internal async ValueTask DeliverAsync(List<ScopeNotice> batch, long generation)
    {
        try
        {
            var first = batch[0];
            if (first.Clear)
            {
                this._writeFence = null;
                await this.ClearEdgesAsync().ConfigureAwait(false);
                return;
            }

            if (this.IsDisposed || this.IsDisposing)
            {
                return;
            }

            // The mailbox is the sole writer: this non-awaiting section commits both halves together.
            if (first.ResetPrior && this.OnMap(first))
            {
                await this.ClearEdgesAsync().ConfigureAwait(false);
            }

            this.CollectBatch(batch);
            this.TrimObservingObjectsIfOversized();
            if (!this._delta.HasChanges)
            {
                return;
            }

            this._delta.Materialize();
            try
            {
                await this._delta.SyncEdgesAsync(this._adaptee).ConfigureAwait(false);
            }
            finally
            {
                this.PruneDisposedArrivals();
            }

            if (!first.Silent && this.OnMap(first))
            {
                using var fence = this.WriteFence(first, generation).Enter();
                await this._delta.PublishAsync(this._adaptee, first.Fresh).ConfigureAwait(false);
            }
        }
        finally
        {
            batch.Clear();
            if (batch.Capacity > MaxRetainedObservingCapacity)
            {
                batch.Capacity = DefaultRetainedObservingCapacity;
            }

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

    private ScopeWriteFence WriteFence(ScopeNotice notice, long generation)
    {
        if (this._writeFence?.Matches(notice, generation) != true)
        {
            this._writeFence = new(this._adaptee, this._mailbox, notice.Map, notice.Origin, notice.Binding, generation);
        }

        return this._writeFence;
    }

    private bool OnMap(ScopeNotice notice)
    {
        if (notice.Origin is { } origin && (!this._mailbox.Owns(origin) || this._mailbox.Binding != notice.Binding))
        {
            return false;
        }

        return notice.Map is null || this._adaptee is not Player p || ReferenceEquals(p.CurrentMap, notice.Map);
    }

    private void CollectBatch(List<ScopeNotice> batch)
    {
        bool coalesce = batch.Count > 1 || (batch[0].Left.Count > 0 && batch[0].Entered.Count > 0);
        for (int i = 0; i < batch.Count; i++)
        {
            var notice = batch[i];
            this.CollectDepartures(notice, coalesce);
            this.CollectArrivals(notice, coalesce);
        }
    }

    private void CollectDepartures(ScopeNotice notice, bool coalesce)
    {
        for (int i = 0; i < notice.Left.Count; i++)
        {
            var item = notice.Left[i];
            if (ReferenceEquals(item, this._adaptee) || !this._observingObjects.TryGetValue(item, out var known))
            {
                continue;
            }

            var source = (object?)notice.Origin ?? notice.Map;
            if (known.IsFrom(source, notice.Binding) && this._observingObjects.Remove(item))
            {
                this._delta.Remove(item, coalesce);
            }
        }
    }

    private void CollectArrivals(ScopeNotice notice, bool coalesce)
    {
        if (!this.OnMap(notice))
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

            if (this._observingObjects.TryAdd(item, new((object?)notice.Origin ?? notice.Map, notice.Binding)))
            {
                this._peakObservingCount = Math.Max(this._peakObservingCount, this._observingObjects.Count);
                this._delta.Add(item, coalesce);
            }
        }
    }

    private void PruneDisposedArrivals()
    {
        var disposed = this._delta.DisposedArrivals;
        if (disposed.Count == 0)
        {
            return;
        }

        for (int i = 0; i < disposed.Count; i++)
        {
            this._observingObjects.Remove(disposed[i]);
        }

        this.TrimObservingObjectsIfOversized();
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
        this.TrimObservingObjectsIfOversized();
        if (this.IsDisposing && this._adaptee is IObservable self)
        {
            await self.RemoveObserverAsync(this._adaptee).ConfigureAwait(false);
        }
    }

    private void TrimObservingObjectsIfOversized()
    {
        if (this._peakObservingCount > MaxRetainedObservingCapacity
            && this._observingObjects.Count <= DefaultRetainedObservingCapacity)
        {
            this._observingObjects.TrimExcess(DefaultRetainedObservingCapacity);
            this._peakObservingCount = this._observingObjects.Count;
        }
    }

    private readonly record struct Membership(object? Source, long Binding)
    {
        internal bool IsFrom(object? source, long binding)
            => source is null || this.Source is null
                || (ReferenceEquals(this.Source, source) && this.Binding == binding);
    }
}
