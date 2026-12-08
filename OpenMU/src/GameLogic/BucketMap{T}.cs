// <copyright file="BucketMap{T}.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.Pathfinding;

/// <summary>
/// A two-dimensional map of buckets.
/// </summary>
/// <typeparam name="T">The type of objects which should be hold.</typeparam>
internal class BucketMap<T>
{
    private const int DefaultListCapacity = 4;

    private readonly Bucket<T>[] _list;

    /// <summary>
    /// Initializes a new instance of the <see cref="BucketMap{T}"/> class.
    /// </summary>
    public BucketMap()
    {
        this.BucketSideLength = 4;
        this._list = new Bucket<T>[0x100 / this.BucketSideLength * 0x100 / this.BucketSideLength];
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
        this._list = new Bucket<T>[this.SideLength * this.SideLength];
        if (createLists)
        {
            this.InitList(listCapacity);
        }
    }

    /// <summary>
    /// Gets or sets the length of a side of the map.
    /// This value should be a multiple of <see cref="BucketSideLength"/>.
    /// </summary>
    public int SideLength { get; set; }

    /// <summary>
    /// Gets or sets the length of the bucket side.
    /// </summary>
    /// <value>
    /// The length of the bucket side.
    /// </value>
    public int BucketSideLength { get; set; }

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
        get => this._list[this.GetListIndex(point)];

        set => this._list[this.GetListIndex(point)] = value;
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
        for (int y = minY; y <= maxY; ++y)
        {
            int rowOffset = y * this.SideLength;
            for (int x = minX; x <= maxX; ++x)
            {
                foreach (var entry in this._list[x + rowOffset].Snapshot())
                {
                    if (entry is ILocateable locateable && locateable.IsInRange(point, range))
                    {
                        result.Add(locateable);
                    }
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
        for (int i = minX; maxX >= i; ++i)
        {
            for (int j = minY; maxY >= j; ++j)
            {
                yield return this._list[i + (j * this.SideLength)];
            }
        }
    }

    internal Bucket<T>[] GetBucketsInRangeArray(Point point, int range)
    {
        var (minX, maxX, minY, maxY) = this.GetBucketBounds(point, range);
        int width = maxX - minX + 1;
        int height = maxY - minY + 1;
        if (width <= 0 || height <= 0)
        {
            return [];
        }

        var result = new Bucket<T>[width * height];
        int index = 0;
        for (int i = minX; i <= maxX; ++i)
        {
            for (int j = minY; j <= maxY; ++j)
            {
                result[index++] = this._list[i + (j * this.SideLength)];
            }
        }

        return result;
    }

    internal TTarget? FindNearest<TTarget>(Point p, int range, Predicate<TTarget> eligible)
        where TTarget : class, ILocateable
    {
        TTarget? best = null;
        int bestDistance = int.MaxValue;
        var (minX, maxX, minY, maxY) = this.GetBucketBounds(p, range);
        for (int y = minY; y <= maxY; y++)
        {
            for (int x = minX; x <= maxX; x++)
            {
                foreach (var obj in this._list[x + (y * this.SideLength)].Snapshot())
                {
                    if (obj is TTarget t)
                    {
                        var at = t.Position;
                        int dx = at.X - p.X;
                        int dy = at.Y - p.Y;
                        int dist = (dx * dx) + (dy * dy);
                        if (Math.Abs(dx) <= range && Math.Abs(dy) <= range && dist < bestDistance && eligible(t))
                        {
                            bestDistance = dist;
                            best = t;
                        }
                    }
                }
            }
        }

        return best;
    }

    private (int MinX, int MaxX, int MinY, int MaxY) GetBucketBounds(Point point, int range)
    {
        int maxCoordinate = (this.SideLength - 1) * this.BucketSideLength;
        int maxX = Math.Min(point.X + range, maxCoordinate) / this.BucketSideLength;
        int maxY = Math.Min(point.Y + range, maxCoordinate) / this.BucketSideLength;
        int minX = Math.Max(point.X - range, 0) / this.BucketSideLength;
        int minY = Math.Max(point.Y - range, 0) / this.BucketSideLength;
        return (minX, maxX, minY, maxY);
    }

    private int GetListIndex(Point point)
        => (point.X / this.BucketSideLength) + ((point.Y / this.BucketSideLength) * this.SideLength);

    private void InitList(int listCapacity)
    {
        for (int i = 0; i < this._list.Length; ++i)
        {
            this._list[i] = new Bucket<T>(listCapacity);
        }
    }
}
