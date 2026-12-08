// <copyright file="ScopeFrames.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Bounded frame ranges use the protocol's actual count and length limits.
// A static builder receives its state explicitly; all output obeys the normal connection writer lock.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using System.Collections.Concurrent;
using System.Threading;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Network;

internal static class ScopeFrames
{
    internal delegate int Writer<T, TState>(
        IConnection connection, IReadOnlyList<T> values, int first, int count, TState state);

    internal static ValueTask SendAsync<T, TState>(
        IConnection connection,
        IReadOnlyList<T> values,
        int first,
        int count,
        TState state,
        Writer<T, TState> write)
        => SendAsync(
            connection,
            (values, first, count, state, write),
            static (c, s) => s.write(c, s.values, s.first, s.count, s.state));

    internal static async ValueTask SendAsync<TState>(
        IConnection connection,
        TState state,
        Func<IConnection, TState, int> write)
    {
        if (!connection.Connected)
        {
            return;
        }

        using var guard = await connection.OutputLock.LockAsync().ConfigureAwait(false);
        if (!connection.Connected || (ScopeViewCalls.StaleRecipient is RemotePlayer stale
            && ReferenceEquals(stale.Connection, connection)))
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
        IConnection connection,
        IEnumerable<T> source,
        int limit,
        TState state,
        Writer<T, TState> write,
        bool emitEmpty = false)
    {
        ArgumentOutOfRangeException.ThrowIfLessThan(limit, 1);
        if (!connection.Connected)
        {
            return;
        }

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

// Cross-thread bounded lock-free scratch pool. Async awaits frequently resume on another thread-pool worker.
internal sealed class ScopeScratch<T> : List<T>, IDisposable
{
    private const int MaxCapacity = 1024;
    private const int MaxPooled = 64;
    private static readonly ConcurrentQueue<ScopeScratch<T>> Pool = new();
    private static int _pooledCount;
    private int _rented;

    private ScopeScratch()
    {
        this._rented = 1;
    }

    internal static int PooledCount => Volatile.Read(ref _pooledCount);

    internal static ScopeScratch<T> Rent()
    {
        while (Pool.TryDequeue(out var list))
        {
            Interlocked.Decrement(ref _pooledCount);
            if (Interlocked.Exchange(ref list._rented, 1) == 0)
            {
                return list;
            }
        }

        return new ScopeScratch<T>();
    }

    public void Dispose()
    {
        if (Interlocked.Exchange(ref this._rented, 0) == 0)
        {
            return;
        }

        this.Clear();
        if (this.Capacity > MaxCapacity)
        {
            return;
        }

        if (Interlocked.Increment(ref _pooledCount) <= MaxPooled)
        {
            Pool.Enqueue(this);
            return;
        }

        Interlocked.Decrement(ref _pooledCount);
    }
}
