// <copyright file="ScopedGridNetwork.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding;

using System.Numerics;

/// <summary>
/// Network which is built of a two-dimensional grid of nodes where
/// each coordinate has a fixed cost to reach it from any direction.
/// The network proves the nodes of a smaller scope of the grid.
/// </summary>
public sealed class ScopedGridNetwork : BaseGridNetwork
{
    private readonly Node?[] _gridNodes;
    private readonly byte _maximumSegmentSideLength;
    private readonly byte _minimumSegmentSideLength;
    private uint _generation = 1;
    private int _bitsPerCoordinate;
    private byte _actualSegmentSideLength;

    /// <summary>
    /// The offset of the <see cref="_gridNodes"/> in which the calculation takes place.
    /// </summary>
    private Point _segmentOffset;

    /// <summary>
    /// Initializes a new instance of the <see cref="ScopedGridNetwork" /> class.
    /// </summary>
    /// <param name="allowDiagonals">If set to <c>true</c>, diagonal traveling is allowed.</param>
    /// <param name="maximumSegmentSideLength">Maximum Length of the segment side. Should be a power of 2.</param>
    /// <param name="minimumSegmentSideLength">Minimum length of the segment side. Should be a power of 2.</param>
    public ScopedGridNetwork(bool allowDiagonals = true, byte maximumSegmentSideLength = 16, byte minimumSegmentSideLength = 8)
    : base(allowDiagonals)
    {
        if (minimumSegmentSideLength == 0 || !BitOperations.IsPow2(minimumSegmentSideLength))
        {
            throw new ArgumentOutOfRangeException(
                nameof(minimumSegmentSideLength),
                "Minimum segment side length must be a non-zero power of 2.");
        }

        if (maximumSegmentSideLength < minimumSegmentSideLength || !BitOperations.IsPow2(maximumSegmentSideLength))
        {
            throw new ArgumentOutOfRangeException(
                nameof(maximumSegmentSideLength),
                "Maximum segment side length must be a power of 2 and greater than or equal to minimumSegmentSideLength.");
        }

        this._gridNodes = new Node[maximumSegmentSideLength * maximumSegmentSideLength];
        this._maximumSegmentSideLength = maximumSegmentSideLength;
        this._minimumSegmentSideLength = minimumSegmentSideLength;
    }

    /// <inheritdoc/>
    public override Node? GetNodeAt(Point position)
    {
        var nodeIndex = this.GetIndexOfPoint(position.X, position.Y);
        if (nodeIndex < 0 || nodeIndex >= this._actualSegmentSideLength * this._actualSegmentSideLength)
        {
            return null;
        }

        return Touch(ref this._gridNodes[nodeIndex], position, this._generation);
    }

    /// <inheritdoc/>
    public override bool Prepare(Point start, Point end, byte[,] grid, bool includeSafezone)
    {
        var diffX = Math.Abs(end.X - start.X);
        var diffY = Math.Abs(end.Y - start.Y);
        if (diffX > this._maximumSegmentSideLength - 1 || diffY > this._maximumSegmentSideLength - 1)
        {
            return false;
        }

        this._actualSegmentSideLength = this._minimumSegmentSideLength;
        while ((diffX > this._actualSegmentSideLength - 1 || diffY > this._actualSegmentSideLength - 1)
               && this._actualSegmentSideLength < this._maximumSegmentSideLength)
        {
            this._actualSegmentSideLength *= 2;
        }

        this._bitsPerCoordinate = BitOperations.Log2(this._actualSegmentSideLength);

        // Centre the inclusive [min,max] interval, not two separately truncated half-coordinates.
        var offsetX = GetOffset(Math.Min(start.X, end.X), diffX, grid.GetLength(0));
        var offsetY = GetOffset(Math.Min(start.Y, end.Y), diffY, grid.GetLength(1));
        this._segmentOffset = new(offsetX, offsetY);
        this._generation = NextGeneration(this._generation, this._gridNodes);
        return base.Prepare(start, end, grid, includeSafezone);

        byte GetOffset(byte min, int difference, int gridSize)
        {
            var offset = Math.Max(min - ((this._actualSegmentSideLength - 1 - difference) / 2), 0);
            offset = Math.Min(offset, Math.Max(gridSize - this._actualSegmentSideLength, 0));
            return (byte)offset;
        }
    }

    /// <inheritdoc />
    protected override bool IsWithinBounds(byte x, byte y)
    {
        return base.IsWithinBounds(x, y)
               && x >= this._segmentOffset.X
               && y >= this._segmentOffset.Y
               && x < this._segmentOffset.X + this._actualSegmentSideLength
               && y < this._segmentOffset.Y + this._actualSegmentSideLength;
    }

    /// <inheritdoc/>
    protected override Node GetNodeAtValidated(Point position)
    {
        var offsetX = position.X - this._segmentOffset.X;
        var offsetY = position.Y - this._segmentOffset.Y;
        var nodeIndex = (offsetY << this._bitsPerCoordinate) + offsetX;
        return Touch(ref this._gridNodes[nodeIndex], position, this._generation);
    }

    private int GetIndexOfPoint(int x, int y)
    {
        y -= this._segmentOffset.Y;
        x -= this._segmentOffset.X;

        if (x < 0 || y < 0 || x >= this._actualSegmentSideLength || y >= this._actualSegmentSideLength)
        {
            return -1;
        }

        return (y << this._bitsPerCoordinate) + x;
    }
}
