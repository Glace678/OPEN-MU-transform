// <copyright file="Bucket{T}.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Collections;
using MUnique.OpenMU.PlugIns;

/// <summary>A spatial bucket with stable read snapshots; enumeration never retains a lock.</summary>
public sealed class Bucket<T> : IEnumerable<T>
{
    private readonly HashSet<T> _items;
    private T[]? _snapshot = [];

    /// <summary>Initializes a bucket with a pre-sized member list.</summary>
    public Bucket(int capacity) => this._items = new(capacity);

    /// <summary>Occurs when a member enters.</summary>
    public event AsyncEventHandler<T>? ItemAdded;

    /// <summary>Occurs when a member leaves.</summary>
    public event AsyncEventHandler<T>? ItemRemoved;

    /// <summary>Gets the current count.</summary>
    public int Count
    {
        get
        {
            lock (this._items)
            {
                return this._items.Count;
            }
        }
    }

    /// <summary>Adds one member, then waits for each independent subscriber.</summary>
    public ValueTask AddAsync(T item) => this.Insert(item) ? this.NotifyAsync(item, true) : ValueTask.CompletedTask;

    /// <summary>Removes one member, then waits for each independent subscriber.</summary>
    public async ValueTask<bool> RemoveAsync(T item)
    {
        if (!this.Erase(item))
        {
            return false;
        }

        await this.NotifyAsync(item, false).ConfigureAwait(false);
        return true;
    }

    /// <inheritdoc/>
    public IEnumerator<T> GetEnumerator() => ((IEnumerable<T>)this.Snapshot()).GetEnumerator();

    /// <inheritdoc/>
    IEnumerator IEnumerable.GetEnumerator() => this.GetEnumerator();

    internal T[] Snapshot()
    {
        lock (this._items)
        {
            return this._snapshot ??= [.. this._items];
        }
    }

    internal bool Insert(T item)
    {
        lock (this._items)
        {
            if (!this._items.Add(item))
            {
                return false;
            }

            this._snapshot = null;
            return true;
        }
    }

    internal bool Erase(T item)
    {
        lock (this._items)
        {
            if (!this._items.Remove(item))
            {
                return false;
            }

            this._snapshot = null;
            return true;
        }
    }

    internal async ValueTask NotifyAsync(T item, bool added)
    {
        var handlers = added ? this.ItemAdded : this.ItemRemoved;
        List<Exception>? faults = null;
        foreach (var handler in Delegate.EnumerateInvocationList(handlers))
        {
            try
            {
                await handler(item).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                (faults ??= []).Add(ex);
            }
        }

        if (faults is not null)
        {
            throw new AggregateException(faults);
        }
    }
}
