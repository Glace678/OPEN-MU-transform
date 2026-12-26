// <copyright file="BucketBounds.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

/// <summary>An inclusive axis-aligned rectangle of spatial bucket coordinates.</summary>
/// <param name="MinX">The minimum bucket X coordinate (inclusive).</param>
/// <param name="MaxX">The maximum bucket X coordinate (inclusive).</param>
/// <param name="MinY">The minimum bucket Y coordinate (inclusive).</param>
/// <param name="MaxY">The maximum bucket Y coordinate (inclusive).</param>
internal readonly record struct BucketBounds(int MinX, int MaxX, int MinY, int MaxY)
{
    /// <summary>Gets an empty rectangle containing no buckets.</summary>
    public static BucketBounds Empty => new(0, -1, 0, -1);

    /// <summary>Gets a value indicating whether this rectangle contains no buckets.</summary>
    public bool IsEmpty => this.MinX > this.MaxX || this.MinY > this.MaxY;

    /// <summary>Determines whether the bucket coordinates fall inside this rectangle.</summary>
    /// <param name="x">The bucket X coordinate.</param>
    /// <param name="y">The bucket Y coordinate.</param>
    /// <returns><c>true</c> if the coordinates are within bounds; otherwise, <c>false</c>.</returns>
    public bool Contains(int x, int y) => x >= this.MinX && x <= this.MaxX && y >= this.MinY && y <= this.MaxY;

    /// <summary>Determines whether this rectangle overlaps another rectangle.</summary>
    /// <param name="other">The other rectangle.</param>
    /// <returns><c>true</c> if both rectangles are non-empty and overlap; otherwise, <c>false</c>.</returns>
    public bool Intersects(BucketBounds other) =>
        !this.IsEmpty && !other.IsEmpty
        && this.MinX <= other.MaxX && this.MaxX >= other.MinX
        && this.MinY <= other.MaxY && this.MaxY >= other.MinY;
}
