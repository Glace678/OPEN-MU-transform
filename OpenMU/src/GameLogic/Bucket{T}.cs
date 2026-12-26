// <copyright file="Bucket{T}.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 空间桶的紧凑数组与索引映射实现，支持 O(1) 插入、交换删除、无锁缓存快照与滞回缩容。
// 入口：AddAsync、RemoveAsync、Snapshot、Insert、Erase
// 协作者：BucketMap<T>、BucketAreaOfInterestManager
// 不变量：_items[0.._count) 与 _indices 一一对应；已发布快照数组永不修改。
namespace MUnique.OpenMU.GameLogic;

using System.Collections;
using System.Threading;
using MUnique.OpenMU.PlugIns;

/// <summary>A spatial bucket with stable read snapshots; enumeration never retains a lock.</summary>
public sealed class Bucket<T> : IEnumerable<T>
{
    private const int DefaultMinCapacity = 4;
    private const int MinTrimCapacity = 16;

    private readonly object _lock = new();
    private readonly int _initialCapacity;

#pragma warning disable CS8714 // Preserve public Bucket<T> signature without adding a notnull constraint.
    private Dictionary<T, int> _indices = new();
#pragma warning restore CS8714

    private T[] _items = [];
    private int _count;
    private T[]? _snapshot = [];

    /// <summary>Initializes a bucket with a pre-sized member list.</summary>
    public Bucket(int capacity)
        : this(capacity, -1)
    {
    }

    internal Bucket(int capacity, int mapIndex)
    {
        ArgumentOutOfRangeException.ThrowIfNegative(capacity);
        this._initialCapacity = capacity;
        this.MapIndex = mapIndex;
    }

    /// <summary>Occurs when a member enters.</summary>
    public event AsyncEventHandler<T>? ItemAdded;

    /// <summary>Occurs when a member leaves.</summary>
    public event AsyncEventHandler<T>? ItemRemoved;

    /// <summary>Gets the current count.</summary>
    public int Count => Volatile.Read(ref this._count);

    internal int MapIndex { get; }

    internal int Capacity
    {
        get
        {
            lock (this._lock)
            {
                return Math.Max(this._items.Length, this._indices.Capacity);
            }
        }
    }

    internal bool IsReclaimable
    {
        get
        {
            lock (this._lock)
            {
                return this._count == 0 && this.ItemAdded is null && this.ItemRemoved is null;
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
        var cached = Volatile.Read(ref this._snapshot);
        if (cached is not null)
        {
            return cached;
        }

        lock (this._lock)
        {
            if (this._snapshot is not null)
            {
                return this._snapshot;
            }

            if (this._count == 0)
            {
                Volatile.Write(ref this._snapshot, []);
                return [];
            }

            var copy = new T[this._count];
            Array.Copy(this._items, 0, copy, 0, this._count);
            Volatile.Write(ref this._snapshot, copy);
            return copy;
        }
    }

    internal bool Insert(T item)
    {
        lock (this._lock)
        {
            if (!this._indices.TryAdd(item, this._count))
            {
                return false;
            }

            if (this._count == this._items.Length)
            {
                int nextLength = this._items.Length == 0
                    ? Math.Max(DefaultMinCapacity, this._initialCapacity)
                    : this._items.Length * 2;
                Array.Resize(ref this._items, nextLength);
            }

            this._items[this._count] = item;
            Volatile.Write(ref this._count, this._count + 1);
            Volatile.Write(ref this._snapshot, null);
            return true;
        }
    }

    internal bool Erase(T item)
    {
        lock (this._lock)
        {
            if (!this._indices.Remove(item, out int index))
            {
                return false;
            }

            int lastIndex = this._count - 1;
            if (index != lastIndex)
            {
                var moved = this._items[lastIndex];
                this._items[index] = moved;
                this._indices[moved] = index;
            }

            this._items[lastIndex] = default!;
            Volatile.Write(ref this._count, lastIndex);
            this.TrimIfOversized();
            Volatile.Write(ref this._snapshot, lastIndex == 0 ? [] : null);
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

    private void TrimIfOversized()
    {
        int trimFloor = Math.Max(MinTrimCapacity, this._initialCapacity);
        if (this._count == 0)
        {
            if (this._items.Length > trimFloor)
            {
                this._items = [];
            }

            if (this._indices.Capacity > trimFloor)
            {
                this._indices = new();
            }

            return;
        }

        int targetCapacity = Math.Max(trimFloor, this._count * 2);
        if (this._items.Length > trimFloor && this._count <= this._items.Length / 4)
        {
            Array.Resize(ref this._items, targetCapacity);
        }

        if (this._indices.Capacity > trimFloor && this._count <= this._indices.Capacity / 4)
        {
            this._indices.TrimExcess(targetCapacity);
        }
    }
}
