// <copyright file="BaseGridNetwork.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding;

/// <summary>
/// Base class for grid networks.
/// </summary>
public abstract class BaseGridNetwork : INetwork
{
    /// <summary>
    /// The grid node value of an unreachable grid coordinate.
    /// </summary>
    private const byte UnreachableGridNodeValue = 0;

    /// <summary>
    /// The bit flag which marks a safezone node.
    /// </summary>
    private const byte SafezoneBitFlag = 0b1000_0000;

    /// <summary>
    /// The bit mask for the cost of a node.
    /// </summary>
    private const byte CostBitMask = 0b0111_1111;

    private static readonly sbyte[] DirectionOffsetsX = { 0, 1, 0, -1, 1, 1, -1, -1 };
    private static readonly sbyte[] DirectionOffsetsY = { -1, 0, 1, 0, -1, 1, 1, -1 };

    private readonly int _numberOfDirections;
    private ushort _gridWidth;
    private ushort _gridHeight;

    /// <summary>
    /// The two-dimensional grid.
    /// For each coordinate it contains the cost of traveling to it from a neighbor coordinate.
    /// The value of 0 means, that the coordinate is unreachable.
    /// </summary>
    private byte[,]? _grid;

    /// <summary>
    /// A flag, if safezone nodes should be included in the network.
    /// </summary>
    private bool _includeSafezone;

    /// <summary>
    /// Initializes a new instance of the <see cref="BaseGridNetwork"/> class.
    /// </summary>
    /// <param name="allowDiagonals">If set to <c>true</c>, diagonal traveling is allowed.</param>
    protected BaseGridNetwork(bool allowDiagonals)
    {
        this._numberOfDirections = allowDiagonals ? 8 : 4;
    }

    /// <summary>Gets the configured number of neighbor directions.</summary>
    internal int DirectionCount => this._numberOfDirections;

    /// <inheritdoc/>
    public virtual bool Prepare(Point start, Point end, byte[,] grid, bool includeSafezone)
    {
        this._grid = grid;
        this._gridWidth = (ushort)(grid.GetUpperBound(0) + 1);
        this._gridHeight = (ushort)(grid.GetUpperBound(1) + 1);
        this._includeSafezone = includeSafezone;
        return true;
    }

    /// <summary>
    /// Clears the reference to the last prepared terrain grid so pooled instances do not retain closed maps.
    /// </summary>
    public virtual void ClearGrid()
    {
        this._grid = null;
        this._gridWidth = 0;
        this._gridHeight = 0;
        this._includeSafezone = false;
    }

    /// <inheritdoc/>
    /// <remarks>
    /// Not sure, if the implementation should really filter out nodes based on their status and cost.
    /// </remarks>
    public IEnumerable<Node> GetPossibleNextNodes(Node node)
    {
        for (var i = 0; i < this.DirectionCount; i++)
        {
            if (this.TryRelax(node, i) is { } next)
            {
                yield return next;
            }
        }
    }

    /// <inheritdoc />
    public abstract Node? GetNodeAt(Point position);

    /// <summary>Checks whether the point belongs to the prepared grid.</summary>
    /// <param name="p">The target point.</param>
    /// <returns>Whether the point is within the prepared bounds.</returns>
    internal bool Contains(Point p) => this.IsWithinBounds(p.X, p.Y);

    /// <summary>Reads movement cost at a validated grid point.</summary>
    /// <param name="p">A point within the prepared grid.</param>
    /// <returns>The movement cost or zero if the point is blocked.</returns>
    internal int CostAt(Point p)
    {
        var value = this._grid![p.X, p.Y];
        return !this._includeSafezone && (value & SafezoneBitFlag) != 0 ? 0 : value & CostBitMask;
    }

    /// <summary>
    /// Checks whether at least one adjacent in-bounds grid point is walkable or equals <paramref name="start"/>.
    /// </summary>
    /// <param name="p">The target point.</param>
    /// <param name="start">The search start point, which may be stepped out of even when unwalkable.</param>
    /// <returns>
    /// <c>true</c> if any configured neighbor is <paramref name="start"/> or is within bounds and walkable;
    /// otherwise, <c>false</c>.
    /// </returns>
    internal bool HasWalkableNeighbor(Point p, Point start)
    {
        for (int direction = 0; direction < this._numberOfDirections; direction++)
        {
            int x = p.X + DirectionOffsetsX[direction];
            int y = p.Y + DirectionOffsetsY[direction];
            if ((uint)x > byte.MaxValue
                || (uint)y > byte.MaxValue
                || !this.IsWithinBounds((byte)x, (byte)y))
            {
                continue;
            }

            var neighbor = new Point((byte)x, (byte)y);
            if (neighbor == start || this.CostAt(neighbor) != UnreachableGridNodeValue)
            {
                return true;
            }
        }

        return false;
    }

    /// <summary>Updates an adjacent node only when the tentative cost improves it.</summary>
    /// <param name="node">The current path node.</param>
    /// <param name="direction">A configured neighbor direction index.</param>
    /// <returns>The improved node, or null if it could not be relaxed.</returns>
    internal Node? TryRelax(Node node, int direction)
    {
        int x = node.X + DirectionOffsetsX[direction], y = node.Y + DirectionOffsetsY[direction];
        if ((uint)x > byte.MaxValue || (uint)y > byte.MaxValue || !this.IsWithinBounds((byte)x, (byte)y))
        {
            return null;
        }

        var p = new Point((byte)x, (byte)y);
        int cost = this.CostAt(p);
        if (cost == UnreachableGridNodeValue || this.GetNodeAtValidated(p) is not { } next || next.Status == NodeStatus.Closed)
        {
            return null;
        }

        int candidate = node.CostUntilNow + cost;
        if (next.Status == NodeStatus.Open && next.CostUntilNow <= candidate)
        {
            return null;
        }

        next.CostUntilNow = candidate;
        return next;
    }

    /// <summary>Advance the lazy reset stamp. A wrap performs a single full reset.</summary>
    /// <param name="current">The current search stamp.</param>
    /// <param name="nodes">The pool to reset on wrap.</param>
    /// <returns>The stamp for the next search.</returns>
    protected static uint NextGeneration(uint current, Node?[] nodes)
    {
        if (current == uint.MaxValue)
        {
            Array.Clear(nodes);
            return 1;
        }

        return current + 1;
    }

    /// <summary>Reuse the slot at a new generation or segment offset.</summary>
    /// <param name="slot">The retained node slot.</param>
    /// <param name="position">The concrete point represented by the slot.</param>
    /// <param name="generation">The current search stamp.</param>
    /// <returns>The initialized, retained node.</returns>
    protected static Node Touch(ref Node? slot, Point position, uint generation)
    {
        var node = slot ??= new Node();
        if (node.Generation != generation)
        {
            node.Generation = generation;
            node.Position = position;
            node.Status = NodeStatus.Undefined;
            node.PreviousNode = null;
        }

        return node;
    }

    /// <summary>
    /// Gets the node at a coordinate already accepted by <see cref="IsWithinBounds"/>.
    /// </summary>
    /// <param name="position">An in-bounds coordinate.</param>
    /// <returns>The corresponding node, if any.</returns>
    protected virtual Node? GetNodeAtValidated(Point position) => this.GetNodeAt(position);

    /// <summary>
    /// Determines whether the coordinates are within bounds of this network.
    /// </summary>
    /// <param name="x">The x.</param>
    /// <param name="y">The y.</param>
    /// <returns>
    ///   <c>true</c> if the coordinates are within bounds of this network; otherwise, <c>false</c>.
    /// </returns>
    protected virtual bool IsWithinBounds(byte x, byte y)
    {
        return x < this._gridWidth && y < this._gridHeight;
    }
}
