// <copyright file="ScopeMailbox.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// The map commits a whole typed delta before waking the existing per-recipient FIFO.
// Same-generation consecutive deltas coalesce in place to eliminate O(N^2) mass-disconnect fan-out storms.
namespace MUnique.OpenMU.GameLogic.Views.World;

using System.Runtime.CompilerServices;
using System.Threading;

internal sealed class ScopeMailbox : IBucketMapObserver
{
    private static readonly ConditionalWeakTable<IBucketMapObserver, ScopeMailbox> Attached = new();
    private readonly ObserverToWorldViewAdapter _owner;
    private readonly LinkedList<PendingNotice> _notices = new();
    private long _generation;
    private long _binding;
    private BucketAreaOfInterestManager? _origin;

    internal ScopeMailbox(ObserverToWorldViewAdapter owner, IWorldObserver recipient)
    {
        this._owner = owner;
        if (recipient is Player mapObserver)
        {
            Attached.GetValue(mapObserver, _ => this);
        }
    }

    public int InfoRange => this._owner.InfoRange;

    public IList<Bucket<ILocateable>> ObservingBuckets => this._owner.ObservingBuckets;

    internal long Binding => Volatile.Read(ref this._binding);

    internal long Generation => Volatile.Read(ref this._generation);

    internal static bool TryGet(IBucketMapObserver recipient, out ScopeMailbox? mailbox)
        => Attached.TryGetValue(recipient, out mailbox);

    // An empty Entered group is the wake-up only. Both rings are filled in the same order,
    // including when independent map locks commit notifications for the same recipient.
    public async ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> unused)
    {
        PendingNotice? pending;
        lock (this._notices)
        {
            if (this._notices.First is not { Value: var head })
            {
                return;
            }

            this._notices.RemoveFirst();
            pending = head;
        }

        try
        {
            var notice = pending.BuildNotice();
            if (notice.Clear || pending.Generation == this.Generation)
            {
                await this._owner.DeliverAsync(notice, pending.Generation).ConfigureAwait(false);
            }

            pending.Completion.TrySetResult();
        }
        catch (Exception ex)
        {
            pending.Completion.TrySetException(ex);
            _ = pending.Completion.Task.Exception;
            throw;
        }
    }

    public ValueTask LocateableAddedAsync(ILocateable item) => this._owner.LocateableAddedAsync(item);

    public ValueTask LocateableRemovedAsync(ILocateable item) => this._owner.LocateableRemovedAsync(item);

    public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> items)
        => this._owner.LocateablesOutOfScopeAsync(items);

    internal bool Owns(BucketAreaOfInterestManager origin)
        => ReferenceEquals(Volatile.Read(ref this._origin), origin);

    internal bool Bind(BucketAreaOfInterestManager origin)
    {
        var prior = Interlocked.Exchange(ref this._origin, origin);
        if (ReferenceEquals(prior, origin))
        {
            return false;
        }

        Interlocked.Increment(ref this._binding);
        return prior is not null;
    }

    internal void Unbind(BucketAreaOfInterestManager origin)
        => Interlocked.CompareExchange(ref this._origin, null, origin);

    internal ValueTask Submit(ScopeNotice notice)
    {
        var delivery = new AoiDelivery();
        this.Post(delivery, notice);
        return delivery.FlushAsync();
    }

    internal void Post(AoiDelivery delivery, ScopeNotice notice)
    {
        lock (this._notices)
        {
            if (notice.Clear)
            {
                Interlocked.Increment(ref this._generation);
            }

            var currentGeneration = Volatile.Read(ref this._generation);
            var stamped = notice.Origin is null ? notice : notice with { Binding = this.Binding };
            if (this._notices.Last is { Value: var tail } && tail.TryMerge(stamped, currentGeneration))
            {
                delivery.PostWakeup(this, tail.Completion.Task, enqueueWakeup: false);
                return;
            }

            var pending = new PendingNotice(stamped, currentGeneration);
            this._notices.AddLast(pending);
            delivery.PostWakeup(this, pending.Completion.Task, enqueueWakeup: true);
        }
    }

    private sealed class PendingNotice(ScopeNotice initial, long generation)
    {
        private ScopeNotice _base = initial;
        private List<ILocateable>? _leftList;
        private List<ILocateable>? _enteredList;
        private HashSet<ILocateable>? _leftSet;
        private HashSet<ILocateable>? _enteredSet;

        internal long Generation { get; } = generation;

        internal TaskCompletionSource Completion { get; } =
            new(TaskCreationOptions.RunContinuationsAsynchronously);

        internal bool TryMerge(ScopeNotice next, long nextGeneration)
        {
            if (this.Generation != nextGeneration
                || this._base.Clear || next.Clear
                || this._base.ResetPrior || next.ResetPrior
                || this._base.Silent != next.Silent
                || !ReferenceEquals(this._base.Map, next.Map)
                || !ReferenceEquals(this._base.Origin, next.Origin)
                || this._base.Binding != next.Binding)
            {
                return false;
            }

            var currentEnteredCount = this._enteredList?.Count ?? this._base.Entered.Count;
            if (currentEnteredCount > 0 && next.Entered.Count > 0 && this._base.Fresh != next.Fresh)
            {
                return false;
            }

            if (this.EnteredOverlaps(next.Left))
            {
                return false;
            }

            if (currentEnteredCount == 0 && next.Entered.Count > 0)
            {
                this._base = this._base with { Fresh = next.Fresh };
            }

            this.AppendLeft(next.Left);
            this.AppendEntered(next.Entered);
            return true;
        }

        internal ScopeNotice BuildNotice()
        {
            var left = this._leftList is { } mergedLeft ? mergedLeft : this._base.Left;
            var entered = this._enteredList is { } mergedEntered ? mergedEntered : this._base.Entered;
            return this._base with { Left = left, Entered = entered };
        }

        private static void AppendUnique(
            IReadOnlyList<ILocateable> existing,
            IReadOnlyList<ILocateable> incoming,
            ref List<ILocateable>? list,
            ref HashSet<ILocateable>? set)
        {
            if (incoming.Count == 0)
            {
                return;
            }

            if (list is null)
            {
                list = new List<ILocateable>(existing.Count + incoming.Count);
                for (var i = 0; i < existing.Count; i++)
                {
                    list.Add(existing[i]);
                }
            }

            if (set is null && list.Count + incoming.Count > 8)
            {
                set = new HashSet<ILocateable>(list, ReferenceEqualityComparer.Instance);
            }

            for (var i = 0; i < incoming.Count; i++)
            {
                var item = incoming[i];
                if (set is not null)
                {
                    if (set.Add(item))
                    {
                        list.Add(item);
                    }
                }
                else if (!ContainsReference(list, item))
                {
                    list.Add(item);
                }
            }
        }

        private static bool ContainsReference(IReadOnlyList<ILocateable> items, ILocateable candidate)
        {
            for (var i = 0; i < items.Count; i++)
            {
                if (ReferenceEquals(items[i], candidate))
                {
                    return true;
                }
            }

            return false;
        }

        private bool EnteredOverlaps(IReadOnlyList<ILocateable> nextLeft)
        {
            if (nextLeft.Count == 0)
            {
                return false;
            }

            if (this._enteredSet is { } set)
            {
                for (var i = 0; i < nextLeft.Count; i++)
                {
                    if (set.Contains(nextLeft[i]))
                    {
                        return true;
                    }
                }

                return false;
            }

            var entered = (IReadOnlyList<ILocateable>?)this._enteredList ?? this._base.Entered;
            if (entered.Count == 0)
            {
                return false;
            }

            for (var i = 0; i < nextLeft.Count; i++)
            {
                if (ContainsReference(entered, nextLeft[i]))
                {
                    return true;
                }
            }

            return false;
        }

        private void AppendLeft(IReadOnlyList<ILocateable> incoming)
            => AppendUnique(this._base.Left, incoming, ref this._leftList, ref this._leftSet);

        private void AppendEntered(IReadOnlyList<ILocateable> incoming)
            => AppendUnique(this._base.Entered, incoming, ref this._enteredList, ref this._enteredSet);
    }
}

internal readonly record struct ScopeNotice(
    IReadOnlyList<ILocateable> Left,
    IReadOnlyList<ILocateable> Entered,
    GameMap? Map = null,
    bool Fresh = false,
    bool Clear = false,
    bool Silent = false,
    bool ResetPrior = false,
    BucketAreaOfInterestManager? Origin = null,
    long Binding = 0);

// An immutable singleton can safely outlive an asynchronous plug-in and costs nothing on fan-out.
internal static class ScopeSingleton<T>
    where T : class
{
    private static readonly ConditionalWeakTable<T, T[]> Items = new();

    internal static T[] Of(T item) => Items.GetValue(item, static value => [value]);
}
