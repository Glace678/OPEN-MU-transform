// Bounded frame ranges use the protocol's actual count and length limits.
// A static builder receives its state explicitly; all output obeys the normal connection writer lock.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using MUnique.OpenMU.Network;

internal static class ScopeFrames
{
    internal delegate int Writer<T, TState>(
        IConnection connection, IReadOnlyList<T> values, int first, int count, TState state);

    internal static ValueTask SendAsync<T, TState>(
        IConnection connection, IReadOnlyList<T> values, int first, int count, TState state, Writer<T, TState> write)
        => SendAsync(connection, (values, first, count, state, write),
            static (c, s) => s.write(c, s.values, s.first, s.count, s.state));

    internal static async ValueTask SendAsync<TState>(IConnection connection, TState state,
        Func<IConnection, TState, int> write)
    {
        if (!connection.Connected)
        {
            return;
        }

        using var guard = await connection.OutputLock.LockAsync().ConfigureAwait(false);
        if (!connection.Connected)
        {
            return;
        }

        int bytes = write(connection, state);
        if (bytes > 0)
        {
            connection.Output.Advance(bytes);
            await connection.Output.FlushAsync().ConfigureAwait(false);
        }
    }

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

    internal static ScopeScratch<T> Rent()
    {
        var list = _available;
        _available = null;
        return list ?? new();
    }

    public void Dispose()
    {
        this.Clear();
        if (this.Capacity <= 1024)
        {
            _available = this;
        }
    }
}
