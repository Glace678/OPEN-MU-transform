// <copyright file="BucketMap{T}.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 二维空间桶网格，支持按需懒创建、空闲槽零分配读取、无锁 FindNearest 与空桶回收。
// 入口：this[Point]、GetInRange、GetOrCreateBucketsInRange、FindNearest、TryReclaim
// 协作者：Bucket<T>、BucketAreaOfInterestManager
// 不变量：槽位发布与回收均使用原子/易失语义，无锁读线程不会观察到半初始化桶。
namespace MUnique.OpenMU.GameLogic;

using System.Threading;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// A two-dimensional map of buckets.
/// </summary>
/// <typeparam name="T">The type of objects which should be hold.</typeparam>
internal class BucketMap<T>
{
    private const int DefaultListCapacity = 4;

    private readonly Bucket<T>?[] _list;
    private readonly int _listCapacity;

    /// <summary>
    /// Initializes a new instance of the <see cref="BucketMap{T}"/> class.
    /// </summary>
    public BucketMap()
    {
        this.BucketSideLength = 4;
        this.SideLength = 0x100 / this.BucketSideLength;
        this._listCapacity = DefaultListCapacity;
        this._list = new Bucket<T>?[this.SideLength * this.SideLength];
        this.InitList(DefaultListCapacity);
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="BucketMap{T}"/> class.
    /// </summary>
    /// <param name="sideLength">Length of the side.</param>
    /// <param name="createLists">if set to <c>true</c> the all lists are created now, and not by demand.</param>
    /// <param name="listCapacity">The list capacity.</param>
    /// <param name="bucketSideLength">Length of the bucket side.</param>
    /// <exception cref="System.ArgumentException">SideLength must be a multiple of BucketSideLength.</exception>
    public BucketMap(int sideLength, bool createLists, int listCapacity, int bucketSideLength)
    {
        if (sideLength % bucketSideLength != 0)
        {
            throw new ArgumentException(
                $"SideLength ({sideLength}) must be a multiple of BucketSideLength ({bucketSideLength}).");
        }

        this.BucketSideLength = bucketSideLength;
        this.SideLength = sideLength / bucketSideLength;
        this._listCapacity = listCapacity;
        this._list = new Bucket<T>?[this.SideLength * this.SideLength];
        if (createLists)
        {
            this.InitList(listCapacity);
        }
    }

    /// <summary>
    /// Gets or sets the length of a side of the map. This value should be a multiple of <see cref="BucketSideLength"/>.
    /// </summary>
    public int SideLength { get; set; }

    /// <summary>
    /// Gets or sets the length of the bucket side.
    /// </summary>
    /// <value>
    /// The length of the bucket side.
    /// </value>
    public int BucketSideLength { get; set; }

    internal int AllocatedBucketCount
    {
        get
        {
            int count = 0;
            for (int i = 0; i < this._list.Length; i++)
            {
                if (Volatile.Read(ref this._list[i]) is not null)
                {
                    count++;
                }
            }

            return count;
        }
    }

    /// <summary>
    /// Gets or sets the <see cref="Bucket{T}"/> at the specified coordinates.
    /// </summary>
    /// <value>
    /// The <see cref="Bucket{T}"/>.
    /// </value>
    /// <param name="point">The coordinates.</param>
    /// <returns>The <see cref="Bucket{T}"/> at the specified coordinates.</returns>
    public Bucket<T> this[Point point]
    {
        get => this.GetOrCreateAt(this.GetListIndex(point));

        set => Volatile.Write(ref this._list[this.GetListIndex(point)], value);
    }

    /// <summary>
    /// Gets the items which are in range of the specified coordinates and range.
    /// </summary>
    /// <param name="point">The coordinates.</param>
    /// <param name="range">The maximum range.</param>
    /// <returns>The items which are in range of the specified coordinate and range.</returns>
    public IEnumerable<ILocateable> GetInRange(Point point, int range)
    {
        var result = new List<ILocateable>();
        var (minX, maxX, minY, maxY) = this.GetBucketBounds(point, range);
        for (int x = minX; x <= maxX; x++)
        {
            for (int y = minY; y <= maxY; y++)
            {
                var bucket = Volatile.Read(ref this._list[x + (y * this.SideLength)]);
                if (bucket is not null)
                {
                    CollectInRange(bucket.Snapshot(), point, range, result);
                }
            }
        }

        return result;
    }

    /// <summary>
    /// Gets the buckets in the specified range of the specified coordinates.
    /// </summary>
    /// <param name="point">The coordinates.</param>
    /// <param name="range">The range.</param>
    /// <returns>The buckets in the specified range of the specified coordinate.</returns>
    public IEnumerable<Bucket<T>> GetBucketsInRange(Point point, int range)
    {
        var (minX, maxX, minY, maxY) = this.GetBucketBounds(point, range);
        for (int x = minX; x <= maxX; x++)
        {
            for (int y = minY; y <= maxY; y++)
            {
                yield return this.GetOrCreateAt(x + (y * this.SideLength));
            }
        }
    }

    internal Bucket<T>[] GetOrCreateBucketsInRange(Point point, int range)
    {
        var (minX, maxX, minY, maxY) = this.GetBucketBounds(point, range);
        var result = new Bucket<T>[(maxX - minX + 1) * (maxY - minY + 1)];
        int cursor = 0;
        for (int x = minX; x <= maxX; x++)
        {
            for (int y = minY; y <= maxY; y++)
            {
                result[cursor++] = this.GetOrCreateAt(x + (y * this.SideLength));
            }
        }

        return result;
    }

    internal Bucket<T>? TryGetBucket(Point point) => Volatile.Read(ref this._list[this.GetListIndex(point)]);

    internal T[] ReadSnapshot(Point point) => this.TryGetBucket(point)?.Snapshot() ?? [];

    internal bool TryReclaim(Bucket<T> bucket)
    {
        int index = bucket.MapIndex;
        if ((uint)index >= (uint)this._list.Length || !bucket.IsReclaimable)
        {
            return false;
        }

        return ReferenceEquals(Interlocked.CompareExchange(ref this._list[index], null, bucket), bucket);
    }

    internal TTarget? FindNearest<TTarget>(Point p, int range, Predicate<TTarget> eligible)
        where TTarget : class, ILocateable
    {
        TTarget? best = null;
        int bestDistance = int.MaxValue;
        var minX = Math.Max(0, p.X - range) / this.BucketSideLength;
        var minY = Math.Max(0, p.Y - range) / this.BucketSideLength;
        var maxX = Math.Min(this.SideLength - 1, (p.X + range) / this.BucketSideLength);
        var maxY = Math.Min(this.SideLength - 1, (p.Y + range) / this.BucketSideLength);
        for (int y = minY; y <= maxY; y++)
        {
            for (int x = minX; x <= maxX; x++)
            {
                var bucket = Volatile.Read(ref this._list[x + (y * this.SideLength)]);
                if (bucket is not null)
                {
                    ScanBucketForNearest(bucket.Snapshot(), p, range, eligible, ref best, ref bestDistance);
                }
            }
        }

        return best;
    }

    private static void CollectInRange(T[] snapshot, Point point, int range, List<ILocateable> result)
    {
        for (int i = 0; i < snapshot.Length; i++)
        {
            if (snapshot[i] is ILocateable obj && obj.IsInRange(point, range))
            {
                result.Add(obj);
            }
        }
    }

    private static void ScanBucketForNearest<TTarget>(
        T[] snapshot,
        Point p,
        int range,
        Predicate<TTarget> eligible,
        ref TTarget? best,
        ref int bestDistance)
        where TTarget : class, ILocateable
    {
        for (int i = 0; i < snapshot.Length; i++)
        {
            if (snapshot[i] is not TTarget target)
            {
                continue;
            }

            var at = target.Position;
            int dx = at.X - p.X;
            int dy = at.Y - p.Y;
            int dist = (dx * dx) + (dy * dy);
            if (Math.Abs(dx) <= range && Math.Abs(dy) <= range && dist < bestDistance && eligible(target))
            {
                bestDistance = dist;
                best = target;
            }
        }
    }

    private (int MinX, int MaxX, int MinY, int MaxY) GetBucketBounds(Point point, int range)
    {
        int maxCoord = (this.SideLength - 1) * this.BucketSideLength;
        int maxX = Math.Min(point.X + range, maxCoord) / this.BucketSideLength;
        int maxY = Math.Min(point.Y + range, maxCoord) / this.BucketSideLength;
        int minX = Math.Max(point.X - range, 0) / this.BucketSideLength;
        int minY = Math.Max(point.Y - range, 0) / this.BucketSideLength;
        return (minX, maxX, minY, maxY);
    }

    private Bucket<T> GetOrCreateAt(int index)
    {
        var existing = Volatile.Read(ref this._list[index]);
        if (existing is not null)
        {
            return existing;
        }

        var created = new Bucket<T>(this._listCapacity, index);
        return Interlocked.CompareExchange(ref this._list[index], created, null) ?? created;
    }

    private int GetListIndex(Point point) =>
        (point.X / this.BucketSideLength) + ((point.Y / this.BucketSideLength) * this.SideLength);

    private void InitList(int listCapacity)
    {
        for (int i = 0; i < this._list.Length; ++i)
        {
            this._list[i] = new Bucket<T>(listCapacity, i);
        }
    }
}