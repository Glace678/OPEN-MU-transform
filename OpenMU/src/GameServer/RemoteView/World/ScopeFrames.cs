// Bounded frame ranges use the protocol's actual count and length limits.
// A static builder receives its state explicitly; all output obeys the normal connection writer lock.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using System.Threading;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Network;

internal static class ScopeFrames
{
    internal delegate int Writer<T, TState>(
        IConnection connection, IReadOnlyList<T> values, int first, int count, TState state);

    internal static ValueTask SendAsync<T, TState>(
        IConnection connection, IReadOnlyList<T> values, int first, int count, TState state, Writer<T, TState> write)
        => SendAsync(connection, (values, first, count, state, write),
            static (c, s) => s.write(c, s.values, s.first, s.count, s.state));

    internal static ValueTask SendAsync<TState>(
        IConnection connection,
        TState state,
        Func<IConnection, TState, int> write,
        CancellationToken cancellationToken = default)
        => connection.SendAsync((state, write), static (c, s) =>
        {
            if (ScopeViewCalls.StaleRecipient is RemotePlayer stale && ReferenceEquals(stale.Connection, c))
            {
                return 0;
            }

            return s.write(c, s.state);
        }, cancellationToken);

    internal static async ValueTask ChunksAsync<T, TState>(
        IConnection connection, IEnumerable<T> source, int limit, TState state, Writer<T, TState> write,
        bool emitEmpty = false)
    {
        ArgumentOutOfRangeException.ThrowIfLessThan(limit, 1);
        var values = source as IReadOnlyList<T> ?? source.ToArray();
        if (emitEmpty && values.Count == 0)
        {
            await SendAsync(connection, values, 0, 0, state, write).ConfigureAwait(false);
        }

        for (int first = 0; first < values.Count; first += limit)
        {
            if (!connection.Connected)
            {
                break;
            }

            int count = Math.Min(limit, values.Count - first);
            await SendAsync(connection, values, first, count, state, write).ConfigureAwait(false);
        }
    }
}

// A busy recipient leases its own collection. Reentrancy can never see an in-flight lease.
internal sealed class ScopeScratch<T> : List<T>, IDisposable
{
    [ThreadStatic]
    private static ScopeScratch<T>? _available;

    [ThreadStatic]
    private static int _availableCount;

    private ScopeScratch<T>? _next;

    internal static ScopeScratch<T> Rent()
    {
        var list = _available;
        if (list is null)
        {
            return new();
        }

        _available = list._next;
        list._next = null;
        _availableCount--;
        return list;
    }

    public void Dispose()
    {
        this.Clear();
        if (this.Capacity <= 1024 && _availableCount < 4)
        {
            this._next = _available;
            _available = this;
            _availableCount++;
        }
    }
}
