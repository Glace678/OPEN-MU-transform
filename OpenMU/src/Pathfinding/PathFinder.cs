// <copyright file="PathFinder.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 地图 A* 寻路、无分配前沿队列和直达快路径。
// Search 和 SearchCore
// 接受网格或自定义网络，实现供玩家与机器人复用。
// 遇到有权格或墙退回 A*；保持并列候选的顺序。

namespace MUnique.OpenMU.Pathfinding;

using System.Diagnostics;
using System.Diagnostics.Metrics;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;

/// <summary>
/// An implementation of the pathfinder which finds paths inside a two-dimensional grid.
/// Concurrent searches sharing a network serialize; independently pooled networks run in parallel.
/// </summary>
public class PathFinder : IPathFinder
{
    private const int DefaultFrontierCapacity = 64;
    private const int MaxRetainedFrontierCapacity = 512;

    private static readonly Meter Meter = new(MeterName);
    private static readonly Counter<long> CurrentSearches = Meter.CreateCounter<long>("CurrentSearches");
    private static readonly Counter<long> CompletedSearches = Meter.CreateCounter<long>("CompletedSearches");
    private static readonly Counter<long> FailedSearches = Meter.CreateCounter<long>("FailedSearches");
    private static readonly Histogram<double> DurationCompletedMs = Meter.CreateHistogram<double>(
        "DurationCompletedMs");
    private static readonly Histogram<double> DurationFailedMs = Meter.CreateHistogram<double>("DurationFailedMs");

    private readonly INetwork _network;
    private readonly IPriorityQueue<Node>? _customQueue;
    private PriorityQueue<Node, (int Cost, int NegativeG, int Ordinal)> _frontier = new(DefaultFrontierCapacity);
    private int _ordinal;

    /// <summary>
    /// Initializes a new instance of the <see cref="PathFinder"/> class.
    /// </summary>
    /// <param name="network">The network on which the pathfinder should operate.</param>
    public PathFinder(INetwork network)
    {
        this._network = network;
        if (network is not BaseGridNetwork grid)
        {
            this.Heuristic = new NoHeuristic();
            return;
        }

        this.Heuristic = grid.DirectionCount == 8 ? new MaximumDistanceOfXorYHeuristic() : new ManhattanHeuristic();
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="PathFinder"/> class.
    /// </summary>
    /// <param name="network">The network on which the pathfinder should operate.</param>
    /// <param name="openList">The open list.</param>
    public PathFinder(INetwork network, IPriorityQueue<Node> openList)
        : this(network)
    {
        this._customQueue = openList;
    }

    /// <summary>
    /// Gets the name of the meter of this class.
    /// </summary>
    public static string MeterName => typeof(PathFinder).FullName ?? nameof(PathFinder);

    /// <summary>
    /// Gets or sets the maximum distance until which the path should be resolved.
    /// </summary>
    public int MaximumDistance { get; set; }

    /// <summary>
    /// Gets or sets the search limit.
    /// </summary>
    public int SearchLimit { get; set; } = 500;

    /// <summary>
    /// Gets or sets the heuristic estimate.
    /// </summary>
    public int HeuristicEstimate { get; set; } = 1;

    /// <summary>
    /// Gets or sets the heuristic.
    /// </summary>
    public IHeuristic Heuristic { get; set; }

    /// <inheritdoc/>
    public IList<PathResultNode>? FindPath(
        Point start,
        Point end,
        byte[,] terrain,
        bool includeSafezone,
        CancellationToken cancellationToken = default)
    {
        lock (this._network)
        {
            var endNode = this.Search(start, end, terrain, includeSafezone, cancellationToken);
            if (endNode is null)
            {
                return null;
            }

            int count = CountSteps(endNode);
            var result = new List<PathResultNode>(count);
            CollectionsMarshal.SetCount(result, count);
            CopyPrefix(endNode, count, CollectionsMarshal.AsSpan(result));
            return result;
        }
    }

    /// <summary>
    /// Writes the first steps in travel order into caller-owned storage. Returns the full path length,
    /// zero at the destination, or -1 on failure. No buffer escapes the call.
    /// </summary>
    /// <param name="start">The start point.</param>
    /// <param name="end">The destination point.</param>
    /// <param name="terrain">The terrain cost grid.</param>
    /// <param name="includeSafezone">If set to <see langword="true"/>, safezone tiles are traversable.</param>
    /// <param name="destination">The caller-owned prefix buffer.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The full path length, zero at the destination, or -1 on failure.</returns>
    public int FindPathPrefix(
        Point start,
        Point end,
        byte[,] terrain,
        bool includeSafezone,
        Span<PathResultNode> destination,
        CancellationToken cancellationToken = default)
    {
        lock (this._network)
        {
            var node = this.Search(start, end, terrain, includeSafezone, cancellationToken);
            if (node is null)
            {
                return -1;
            }

            int count = CountSteps(node);
            CopyPrefix(node, count, destination);
            return count;
        }
    }

    /// <summary>Clears pending candidates and releases any retained terrain reference.</summary>
    public void ResetPathFinder()
    {
        lock (this._network)
        {
            this.ClearFrontier(trimExcess: true);
            if (this._network is BaseGridNetwork grid)
            {
                grid.ClearGrid();
            }
        }
    }

    private static int CountSteps(Node node)
    {
        int count = 0;
        while (node.PreviousNode != node)
        {
            count++;
            node = node.PreviousNode!;
        }

        return count;
    }

    private static void CopyPrefix(Node node, int count, Span<PathResultNode> destination)
    {
        while (count > 0)
        {
            int index = --count;
            var previous = node.PreviousNode!;
            if (index < destination.Length)
            {
                destination[index] = new(node.Position, previous.Position);
            }

            node = previous;
        }
    }

    private void ClearFrontier(bool trimExcess = false)
    {
        if (trimExcess && this._frontier.EnsureCapacity(0) > MaxRetainedFrontierCapacity)
        {
            this._frontier = new(DefaultFrontierCapacity);
        }
        else
        {
            this._frontier.Clear();
        }

        this._customQueue?.Clear();
        this._ordinal = 0;
    }

    private Node? Search(Point start, Point end, byte[,] terrain, bool includeSafezone, CancellationToken token)
    {
        CurrentSearches.Add(1);
        var timestamp = Stopwatch.GetTimestamp();
        try
        {
            var result = this.SearchCore(start, end, terrain, includeSafezone, token);
            (result is null ? FailedSearches : CompletedSearches).Add(1);
            (result is null ? DurationFailedMs : DurationCompletedMs).Record(
                Stopwatch.GetElapsedTime(timestamp).TotalMilliseconds);
            return result;
        }
        finally
        {
            CurrentSearches.Add(-1);
        }
    }

    private Node? SearchCore(Point start, Point end, byte[,] terrain, bool includeSafezone, CancellationToken token)
    {
        this.ClearFrontier();
        if (token.IsCancellationRequested
            || (this.MaximumDistance != 0 && start.EuclideanDistanceTo(end) > this.MaximumDistance)
            || !this._network.Prepare(start, end, terrain, includeSafezone))
        {
            return null;
        }

        var grid = this._network as BaseGridNetwork;
        if (grid is not null
            && (!grid.Contains(start) || !grid.Contains(end) || (start != end && grid.CostAt(end) == 0)))
        {
            return null;
        }

        if (this._network.GetNodeAt(start) is not { } root)
        {
            return null;
        }

        root.CostUntilNow = 0;
        root.PreviousNode = root;
        var heuristic = this.Heuristic;
        if (heuristic is not null)
        {
            heuristic.HeuristicEstimateMultiplier = this.HeuristicEstimate;
        }

        // Symmetry breaking: one monotone unit-cost route proves the grid lower bound.
        // Never skip a weighted neighbour or a wall; use weighted A* if the proof fails.
        if (grid is not null && this._customQueue is null && this.MaximumDistance == 0
            && heuristic is MaximumDistanceOfXorYHeuristic or ManhattanHeuristic
            && this.TryMonotone(grid, root, end, token) is { } direct)
        {
            return direct;
        }

        return this.SearchFrontier(grid, root, start, end, token);
    }

    private Node? TryMonotone(BaseGridNetwork grid, Node node, Point end, CancellationToken token)
    {
        int closed = 0;
        while (node.Position != end)
        {
            if (closed++ >= this.SearchLimit || token.IsCancellationRequested)
            {
                return null;
            }

            int dx = Math.Sign(end.X - node.X);
            int dy = grid.DirectionCount == 8 || dx == 0 ? Math.Sign(end.Y - node.Y) : 0;
            var next = new Point((byte)(node.X + dx), (byte)(node.Y + dy));
            if (grid.CostAt(next) != 1 || grid.GetNodeAt(next) is not { } child)
            {
                return null;
            }

            child.PreviousNode = node;
            node = child;
        }

        return node;
    }

    private void Visit(Node neighbour, Node parent, Point start, Point end)
    {
        if (this.MaximumDistance != 0
            && start.EuclideanDistanceTo(neighbour.Position) + neighbour.Position.EuclideanDistanceTo(end)
                > this.MaximumDistance)
        {
            return;
        }

        neighbour.PreviousNode = parent;
        this.Enqueue(neighbour, this.Heuristic?.CalculateHeuristicDistance(neighbour.Position, end) ?? 0);
    }

    private void Enqueue(Node node, int heuristic)
    {
        node.Status = NodeStatus.Open;
        node.PredictedTotalCost = node.CostUntilNow + heuristic;
        if (this._customQueue is { } custom)
        {
            // A decrease-key must not mutate a key still in a caller-supplied heap.
            custom.Push(new Node
            {
                Position = node.Position,
                PredictedTotalCost = node.PredictedTotalCost,
                CostUntilNow = node.CostUntilNow,
                PreviousNode = node,
            });
        }
        else
        {
            this._frontier.Enqueue(node, (node.PredictedTotalCost, -node.CostUntilNow, this._ordinal++));
        }
    }

    private Node? TryDequeue()
    {
        if (this._customQueue is { } custom)
        {
            return custom.Count == 0 ? null : custom.Pop().PreviousNode;
        }

        return this._frontier.TryDequeue(out var node, out _) ? node : null;
    }

    private Node? SearchFrontier(BaseGridNetwork? grid, Node root, Point start, Point end, CancellationToken token)
    {
        this.Enqueue(root, 0);
        int closed = 0;
        while (!token.IsCancellationRequested && this.TryDequeue() is { } node)
        {
            if (node.Status == NodeStatus.Closed)
            {
                continue;
            }

            if (node.Position == end)
            {
                return node;
            }

            if (closed++ >= this.SearchLimit)
            {
                break;
            }

            node.Status = NodeStatus.Closed;
            this.VisitNeighbours(grid, node, start, end);
        }

        return null;
    }

    [MethodImpl(MethodImplOptions.AggressiveInlining)]
    private void VisitNeighbours(BaseGridNetwork? grid, Node node, Point start, Point end)
    {
        if (grid is null)
        {
            foreach (var neighbour in this._network.GetPossibleNextNodes(node))
            {
                this.Visit(neighbour, node, start, end);
            }

            return;
        }

        for (int direction = 0; direction < grid.DirectionCount; direction++)
        {
            if (grid.TryRelax(node, direction) is { } neighbour)
            {
                this.Visit(neighbour, node, start, end);
            }
        }
    }
}
