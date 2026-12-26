// The map commits a whole typed delta before waking the existing per-recipient FIFO.
// AoiDelivery still owns receipts and reentrant callbacks. No view code runs under either queue lock.
namespace MUnique.OpenMU.GameLogic.Views.World;

using System.Runtime.CompilerServices;

internal readonly record struct ScopeNotice(
    IReadOnlyList<ILocateable> Left, IReadOnlyList<ILocateable> Entered, GameMap? Map = null,
    bool Fresh = false, bool Clear = false, bool Silent = false, bool ResetPrior = false,
    BucketAreaOfInterestManager? Origin = null, long Binding = 0);

internal sealed class ScopeMailbox : IBucketMapObserver, AoiDelivery.IAoiMailboxHolder
{
    private static readonly ConditionalWeakTable<IBucketMapObserver, ScopeMailbox> Attached = new();
    private readonly ObserverToWorldViewAdapter _owner;
    private readonly AoiDelivery.Mailbox _deliveryMailbox;
    private readonly Queue<(ScopeNotice Notice, long Generation)> _notices = new();
    private long _generation;
    private long _binding;
    private BucketAreaOfInterestManager? _origin;

    internal ScopeMailbox(ObserverToWorldViewAdapter owner, IWorldObserver recipient)
    {
        this._owner = owner;
        this._deliveryMailbox = AoiDelivery.CreateMailbox(this);
        if (recipient is Player mapObserver)
        {
            Attached.GetValue(mapObserver, _ => this);
        }
    }

    public int InfoRange => this._owner.InfoRange;

    public IList<Bucket<ILocateable>> ObservingBuckets => this._owner.ObservingBuckets;

    AoiDelivery.Mailbox AoiDelivery.IAoiMailboxHolder.AoiMailbox => this._deliveryMailbox;

    internal static bool TryGet(IBucketMapObserver recipient, out ScopeMailbox? mailbox)
    {
        if (recipient is Player { ScopeMailbox: { } direct })
        {
            mailbox = direct;
            return true;
        }

        return Attached.TryGetValue(recipient, out mailbox);
    }

    internal long Binding => System.Threading.Volatile.Read(ref this._binding);

    internal long Generation => System.Threading.Volatile.Read(ref this._generation);

    internal bool Owns(BucketAreaOfInterestManager origin)
        => ReferenceEquals(System.Threading.Volatile.Read(ref this._origin), origin);

    internal bool Bind(BucketAreaOfInterestManager origin)
    {
        var prior = System.Threading.Interlocked.Exchange(ref this._origin, origin);
        if (ReferenceEquals(prior, origin))
        {
            return false;
        }

        System.Threading.Interlocked.Increment(ref this._binding);
        return prior is not null;
    }

    internal void Unbind(BucketAreaOfInterestManager origin)
        => System.Threading.Interlocked.CompareExchange(ref this._origin, null, origin);

    internal ValueTask Submit(ScopeNotice notice)
    {
        var delivery = AoiDelivery.Rent();
        this.Post(delivery, notice);
        return delivery.FlushAsync();
    }

    internal void Post(AoiDelivery delivery, ScopeNotice notice)
    {
        lock (this._notices)
        {
            if (notice.Clear)
            {
                System.Threading.Interlocked.Increment(ref this._generation);
            }

            var stamped = notice.Origin is null ? notice : notice with { Binding = this.Binding };
            this._notices.Enqueue((stamped, this._generation));
            delivery.Post(this, AoiDelivery.Kind.Entered, group: []);
        }
    }

    // An empty Entered group is the wake-up only. Both rings are filled in the same order,
    // including when independent map locks commit notifications for the same recipient.
    public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> unused)
    {
        ScopeNotice notice;
        long generation;
        lock (this._notices)
        {
            var pending = this._notices.Dequeue();
            if (!pending.Notice.Clear && pending.Generation != this._generation)
            {
                return ValueTask.CompletedTask;
            }

            notice = pending.Notice;
            generation = pending.Generation;
        }

        return this._owner.DeliverAsync(notice, generation);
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
