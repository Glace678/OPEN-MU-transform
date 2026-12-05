// <copyright file="PathFinder.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding;

using System.Diagnostics;
using System.Diagnostics.Metrics;
using System.Threading;

/// <summary>
/// An implementation of the pathfinder which finds paths inside a two-dimensional grid.
/// Concurrent searches sharing a network serialize; independently pooled networks run in parallel.
/// </summary>
public class PathFinder : IPathFinder
{
    private static readonly Meter Meter = new(MeterName);
    private static readonly Counter<long> CurrentSearches = Meter.CreateCounter<long>("CurrentSearches");
    private static readonly Counter<long> CompletedSearches = Meter.CreateCounter<long>("CompletedSearches");
    private static readonly Counter<long> FailedSearches = Meter.CreateCounter<long>("FailedSearches");
    private static readonly Histogram<double> DurationCompletedMs = Meter.CreateHistogram<double>("DurationCompletedMs");
    private static readonly Histogram<double> DurationFailedMs = Meter.CreateHistogram<double>("DurationFailedMs");

    private readonly INetwork _network;
    private readonly PriorityQueue<Node, (int Cost, int NegativeG, int Ordinal)> _frontier = new(64);
    private readonly IPriorityQueue<Node>? _customQueue;
    private int _ordinal;

    /// <summary>
    /// Initializes a new instance of the <see cref="PathFinder"/> class.
    /// </summary>
    /// <param name="network">The network on which the pathfinder should operate.</param>
    public PathFinder(INetwork network)
    {
        this._network = network;
        this.Heuristic = network is BaseGridNetwork grid
            ? grid.DirectionCount == 8 ? new MaximumDistanceOfXorYHeuristic() : new ManhattanHeuristic()
            : new NoHeuristic();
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
    public IList<PathResultNode>? FindPath(Point start, Point end, byte[,] terrain, bool includeSafezone, CancellationToken cancellationToken = default)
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
            System.Runtime.InteropServices.CollectionsMarshal.SetCount(result, count);
            CopyPrefix(endNode, count, System.Runtime.InteropServices.CollectionsMarshal.AsSpan(result));
            return result;
        }
    }

    /// <summary>
    /// Writes the first steps in travel order into caller-owned storage. Returns the full path length,
    /// zero at the destination, or -1 on failure. No buffer escapes the call.
    /// </summary>
    public int FindPathPrefix(Point start, Point end, byte[,] terrain, bool includeSafezone, Span<PathResultNode> destination, CancellationToken cancellationToken = default)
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

    /// <summary>Clears pending candidates.</summary>
    public void ResetPathFinder()
    {
        lock (this._network)
        {
            this.ClearFrontier();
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

    private void ClearFrontier()
    {
        this._frontier.Clear();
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
            (result is null ? DurationFailedMs : DurationCompletedMs).Record(Stopwatch.GetElapsedTime(timestamp).TotalMilliseconds);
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
        if (grid is not null && (!grid.Contains(start) || !grid.Contains(end) || (start != end && grid.CostAt(end) == 0)))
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
            if (grid is not null)
            {
                for (int i = 0; i < grid.DirectionCount; i++)
                {
                    if (grid.TryRelax(node, i) is { } neighbour)
                    {
                        this.Visit(neighbour, node, start, end);
                    }
                }
            }
            else
            {
                foreach (var neighbour in this._network.GetPossibleNextNodes(node))
                {
                    this.Visit(neighbour, node, start, end);
                }
            }
        }

        return null;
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
        if (this.MaximumDistance != 0 && start.EuclideanDistanceTo(neighbour.Position) + neighbour.Position.EuclideanDistanceTo(end) > this.MaximumDistance)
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
            custom.Push(new Node { Position = node.Position, PredictedTotalCost = node.PredictedTotalCost, CostUntilNow = node.CostUntilNow, PreviousNode = node });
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
}
