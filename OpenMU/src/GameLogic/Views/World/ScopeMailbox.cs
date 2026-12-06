// The map commits a whole typed delta before waking the existing per-recipient FIFO.
// AoiDelivery still owns receipts and reentrant callbacks. No view code runs under either queue lock.
namespace MUnique.OpenMU.GameLogic.Views.World;

using System.Runtime.CompilerServices;

internal readonly record struct ScopeNotice(
    IReadOnlyList<ILocateable> Left, IReadOnlyList<ILocateable> Entered, GameMap? Map = null,
    bool Fresh = false, bool Clear = false, bool Silent = false);

internal sealed class ScopeMailbox : IBucketMapObserver
{
    private static readonly ConditionalWeakTable<IBucketMapObserver, ScopeMailbox> Attached = new();
    private readonly ObserverToWorldViewAdapter _owner;
    private readonly Queue<(ScopeNotice Notice, long Generation)> _notices = new();
    private long _generation;

    internal ScopeMailbox(ObserverToWorldViewAdapter owner, IWorldObserver recipient)
    {
        this._owner = owner;
        if (recipient is IBucketMapObserver mapObserver)
        {
            Attached.Add(mapObserver, this);
        }
    }

    public int InfoRange => this._owner.InfoRange;

    public IList<Bucket<ILocateable>> ObservingBuckets => this._owner.ObservingBuckets;

    internal static bool TryGet(IBucketMapObserver recipient, out ScopeMailbox? mailbox)
        => Attached.TryGetValue(recipient, out mailbox);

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
                this._generation++;
            }

            this._notices.Enqueue((notice, this._generation));
            delivery.Post(this, AoiDelivery.Kind.Entered, group: []);
        }
    }

    // An empty Entered group is the wake-up only. Both rings are filled in the same order,
    // including when independent map locks commit notifications for the same recipient.
    public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> unused)
    {
        ScopeNotice notice;
        lock (this._notices)
        {
            var pending = this._notices.Dequeue();
            if (!pending.Notice.Clear && pending.Generation != this._generation)
            {
                return ValueTask.CompletedTask;
            }

            notice = pending.Notice;
        }

        return this._owner.DeliverAsync(notice);
    }

    public ValueTask LocateableAddedAsync(ILocateable item) => this._owner.LocateableAddedAsync(item);

    public ValueTask LocateableRemovedAsync(ILocateable item) => this._owner.LocateableRemovedAsync(item);

    public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> items)
        => this._owner.LocateablesOutOfScopeAsync(items);
}

// An immutable singleton can safely outlive an asynchronous plug-in and costs nothing on fan-out.
internal static class ScopeSingleton<T> where T : class
{
    private static readonly ConditionalWeakTable<T, T[]> Items = new();

    internal static T[] Of(T item) => Items.GetValue(item, static value => [value]);
}
