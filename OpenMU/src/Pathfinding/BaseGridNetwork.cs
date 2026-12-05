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

    /// <inheritdoc/>
    public virtual bool Prepare(Point start, Point end, byte[,] grid, bool includeSafezone)
    {
        this._grid = grid;
        this._gridWidth = (ushort)(grid.GetUpperBound(0) + 1);
        this._gridHeight = (ushort)(grid.GetUpperBound(1) + 1);
        this._includeSafezone = includeSafezone;
        return true;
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

    internal int DirectionCount => this._numberOfDirections;

    internal bool Contains(Point p) => this.IsWithinBounds(p.X, p.Y);

    internal int CostAt(Point p)
    {
        var value = this._grid![p.X, p.Y];
        return !this._includeSafezone && (value & SafezoneBitFlag) != 0 ? 0 : value & CostBitMask;
    }

    internal Node? TryRelax(Node node, int direction)
    {
        int x = node.X + DirectionOffsetsX[direction], y = node.Y + DirectionOffsetsY[direction];
        if ((uint)x > byte.MaxValue || (uint)y > byte.MaxValue || !this.IsWithinBounds((byte)x, (byte)y))
        {
            return null;
        }

        var p = new Point((byte)x, (byte)y);
        int cost = this.CostAt(p);
        if (cost == UnreachableGridNodeValue || this.GetNodeAt(p) is not { } next || next.Status == NodeStatus.Closed)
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

    /// <inheritdoc />
    public abstract Node? GetNodeAt(Point position);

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