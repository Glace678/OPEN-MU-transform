// <copyright file="PathFinderTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.Tests;

using System.Reflection;
using System.Threading;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Tests for the pathfinder.
/// </summary>
[TestFixture]
public class PathFinderTest
{
    private IPathFinder _pathFinder = null!;
    private byte[,] _grid = null!;

    /// <summary>
    /// Sets up the path finder with a basic, unrestricted grid.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        this._grid = new byte[0x100, 0x100];
        for (int x = 100; x < 200; x++)
        {
            for (int y = 100; y < 200; y++)
            {
                this._grid[x, y] = 10;
            }
        }

        // Safezone:
        for (int x = 50; x < 100; x++)
        {
            for (int y = 50; y < 100; y++)
            {
                this._grid[x, y] = 0b1000_0001;
            }
        }

        this._pathFinder = new PathFinder(new ScopedGridNetwork());
    }

    /// <summary>
    /// Tests the straight path.
    /// </summary>
    [Test]
    public void TestStraightPath()
    {
        var start = new Point(110, 100);
        var end = new Point(115, 100);
        var result = this._pathFinder.FindPath(start, end, this._grid, false);
        Assert.That(result, Is.Not.Null);
        var lastNode = result!.LastOrDefault();
        Assert.That(lastNode, Is.Not.Null);
        Assert.That(lastNode.X, Is.EqualTo(end.X));
        Assert.That(lastNode.Y, Is.EqualTo(end.Y));
    }

    /// <summary>
    /// Tests the straight path.
    /// </summary>
    [Test]
    public void TestStraightPath_InSafezone()
    {
        var start = new Point(51, 60);
        var end = new Point(60, 60);
        var result = this._pathFinder.FindPath(start, end, this._grid, true);
        Assert.That(result, Is.Not.Null);
        var lastNode = result!.LastOrDefault();
        Assert.That(lastNode, Is.Not.Null);
        Assert.That(lastNode.X, Is.EqualTo(end.X));
        Assert.That(lastNode.Y, Is.EqualTo(end.Y));
    }

    /// <summary>
    /// Tests the straight path.
    /// </summary>
    [Test]
    public void TestStraightPath_InSafezone_ButNotIncluded()
    {
        var start = new Point(51, 60);
        var end = new Point(60, 60);
        var result = this._pathFinder.FindPath(start, end, this._grid, false);
        Assert.That(result, Is.Null);
    }

    /// <summary>
    /// Tests the diagonal path.
    /// </summary>
    [Test]
    public void TestDiagonalPath()
    {
        var start = new Point(100, 100);
        var end = new Point(110, 110);
        var result = this._pathFinder.FindPath(start, end, this._grid, false);
        Assert.That(result, Is.Not.Null);
        Assert.That(result!.Count, Is.EqualTo(10));
        for (int i = 1; i <= 10; i++)
        {
            Assert.That(result[i - 1].X, Is.EqualTo(start.X + i));
            Assert.That(result[i - 1].Y, Is.EqualTo(start.Y + i));
        }

        Assert.That(result.Last().X, Is.EqualTo(end.X));
        Assert.That(result.Last().Y, Is.EqualTo(end.Y));
    }

    /// <summary>
    /// Tests if no path can be found if the end is on an unreachable coordinate.
    /// </summary>
    [Test]
    public void TestNoPathFound()
    {
        var start = new Point(110, 100);
        var end = new Point(115, 99);
        var result = this._pathFinder.FindPath(start, end, this._grid, false);
        Assert.That(result, Is.Null);
    }

    /// <summary>
    /// Tests that hitting <see cref="PathFinder.SearchLimit"/> in the monotone fast path aborts without touching the frontier.
    /// </summary>
    [Test]
    public void MonotoneSearchLimitAbort_ReturnsNullWithZeroFrontierItems()
    {
        var unitGrid = CreateUniformGrid(128, 128, cost: 1);
        var finder = new PathFinder(new FullGridNetwork(allowDiagonals: true)) { SearchLimit = 25 };

        var result = finder.FindPath(new Point(10, 10), new Point(80, 10), unitGrid, false);

        Assert.That(result, Is.Null);
        Assert.That(GetFrontierCount(finder), Is.Zero);

        Span<PathResultNode> prefix = stackalloc PathResultNode[32];
        var length = finder.FindPathPrefix(new Point(10, 10), new Point(80, 10), unitGrid, false, prefix);

        Assert.That(length, Is.EqualTo(-1));
        Assert.That(GetFrontierCount(finder), Is.Zero);
    }

    /// <summary>
    /// Tests that cancellation during the monotone fast path aborts immediately with zero frontier items.
    /// </summary>
    [Test]
    public void MonotoneCancellationAbort_ReturnsNullWithZeroFrontierItems()
    {
        var unitGrid = CreateUniformGrid(64, 64, cost: 1);
        using var cts = new CancellationTokenSource();
        var network = new CancellingGridNetwork(cts, cancelOnCallNumber: 3);
        var finder = new PathFinder(network) { SearchLimit = 500 };

        var result = finder.FindPath(new Point(5, 5), new Point(30, 5), unitGrid, false, cts.Token);

        Assert.That(result, Is.Null);
        Assert.That(cts.IsCancellationRequested, Is.True);
        Assert.That(GetFrontierCount(finder), Is.Zero);
    }

    /// <summary>
    /// Tests that hitting a wall or weighted tile during the monotone fast path still falls back to frontier search.
    /// </summary>
    [Test]
    public void MonotoneObstacleOrWeight_FallsBackToFrontierAndFindsPath()
    {
        var grid = CreateUniformGrid(32, 32, cost: 1);
        grid[15, 10] = 0; // wall on direct monotone line
        grid[14, 10] = 2; // weighted tile on direct monotone line
        var finder = new PathFinder(new FullGridNetwork(allowDiagonals: true));

        var result = finder.FindPath(new Point(10, 10), new Point(20, 10), grid, false);

        Assert.That(result, Is.Not.Null);
        Assert.That(result!.Last().X, Is.EqualTo(20));
        Assert.That(result!.Last().Y, Is.EqualTo(10));
    }

    /// <summary>
    /// Tests that an isolated walkable target is rejected in O(1) on both full and scoped grid networks.
    /// </summary>
    [Test]
    public void IsolatedTarget_ReturnsNullWithZeroFrontierItems_OnFullAndScopedNetworks()
    {
        var grid = CreateUniformGrid(64, 64, cost: 1);
        var start = new Point(20, 20);
        var isolatedEnd = new Point(26, 20);
        SurroundWithCost(grid, isolatedEnd, cost: 0);

        var fullFinder = new PathFinder(new FullGridNetwork(allowDiagonals: true));
        Assert.That(fullFinder.FindPath(start, isolatedEnd, grid, false), Is.Null);
        Assert.That(GetFrontierCount(fullFinder), Is.Zero);

        var scopedFinder = new PathFinder(new ScopedGridNetwork(allowDiagonals: true));
        Assert.That(scopedFinder.FindPath(start, isolatedEnd, grid, false), Is.Null);
        Assert.That(GetFrontierCount(scopedFinder), Is.Zero);

        // Zero-step path on an isolated tile must still return an empty path.
        var sameTileFull = fullFinder.FindPath(isolatedEnd, isolatedEnd, grid, false);
        Assert.That(sameTileFull, Is.Not.Null);
        Assert.That(sameTileFull, Is.Empty);

        var sameTileScoped = scopedFinder.FindPath(isolatedEnd, isolatedEnd, grid, false);
        Assert.That(sameTileScoped, Is.Not.Null);
        Assert.That(sameTileScoped, Is.Empty);

        // 4-directional grid: diagonal-only neighbors are not reachable.
        grid[25, 19] = 1;
        var fourDirFinder = new PathFinder(new FullGridNetwork(allowDiagonals: false));
        Assert.That(fourDirFinder.FindPath(start, isolatedEnd, grid, false), Is.Null);
        Assert.That(GetFrontierCount(fourDirFinder), Is.Zero);

        // Safezone-surrounded target is isolated when safezone is excluded.
        SurroundWithCost(grid, isolatedEnd, cost: 0b1000_0001);
        Assert.That(fullFinder.FindPath(start, isolatedEnd, grid, false), Is.Null);
        Assert.That(GetFrontierCount(fullFinder), Is.Zero);
    }

    /// <summary>
    /// Tests that a 1-step exit from an unwalkable or excluded-safezone start tile into an adjacent
    /// walkable target surrounded on all other sides is still found, while non-adjacent or diagonal-only
    /// starts in 4-directional mode remain rejected in O(1).
    /// </summary>
    [Test]
    public void AdjacentExitFromUnwalkableOrSafezoneStart_FindsOneStepPath()
    {
        var grid = CreateUniformGrid(32, 32, cost: 1);
        var start = new Point(15, 16);
        var end = new Point(16, 16);
        SurroundWithCost(grid, end, cost: 0);
        grid[start.X, start.Y] = 0b1000_0001; // safezone start, excluded when includeSafezone is false

        var fullFinder = new PathFinder(new FullGridNetwork(allowDiagonals: true));
        var pathFromSafezone = fullFinder.FindPath(start, end, grid, includeSafezone: false);
        Assert.That(pathFromSafezone, Is.Not.Null);
        Assert.That(pathFromSafezone, Has.Count.EqualTo(1));
        Assert.That(pathFromSafezone![0].Point, Is.EqualTo(end));
        Assert.That(pathFromSafezone[0].PreviousPoint, Is.EqualTo(start));

        var scopedFinder = new PathFinder(new ScopedGridNetwork(allowDiagonals: true));
        grid[start.X, start.Y] = 0; // blocked start tile
        var pathFromBlocked = scopedFinder.FindPath(start, end, grid, includeSafezone: false);
        Assert.That(pathFromBlocked, Is.Not.Null);
        Assert.That(pathFromBlocked, Has.Count.EqualTo(1));
        Assert.That(pathFromBlocked![0].Point, Is.EqualTo(end));

        // In 4-directional mode, a diagonal start cannot step directly to end, so O(1) rejection holds.
        var diagonalStart = new Point(15, 15);
        var fourDirFinder = new PathFinder(new FullGridNetwork(allowDiagonals: false));
        Assert.That(fourDirFinder.FindPath(diagonalStart, end, grid, includeSafezone: false), Is.Null);
        Assert.That(GetFrontierCount(fourDirFinder), Is.Zero);
    }

    /// <summary>
    /// Tests distance-bounded <see cref="PathFinder.MaximumDistance"/> parity and large-value overflow safety.
    /// </summary>
    [Test]
    public void MaximumDistance_PreservesVisitParityAndHandlesLargeBounds()
    {
        var grid = CreateUniformGrid(40, 40, cost: 1);
        for (int y = 8; y <= 14; y++)
        {
            grid[15, y] = 0;
        }

        var start = new Point(10, 10);
        var end = new Point(20, 10);
        var finder = new PathFinder(new FullGridNetwork(allowDiagonals: true));

        // Direct distance is 10, but detour around wall requires nodes with d(start, p) + d(p, end) > 10.
        finder.MaximumDistance = 10;
        Assert.That(finder.FindPath(start, end, grid, false), Is.Null);

        finder.MaximumDistance = 14;
        var boundedPath = finder.FindPath(start, end, grid, false);
        Assert.That(boundedPath, Is.Not.Null);
        Assert.That(boundedPath!.Last().X, Is.EqualTo(end.X));
        Assert.That(boundedPath!.Last().Y, Is.EqualTo(end.Y));
        foreach (var step in boundedPath!)
        {
            var point = new Point(step.X, step.Y);
            Assert.That(start.EuclideanDistanceTo(point) + point.EuclideanDistanceTo(end), Is.LessThanOrEqualTo(14.0));
        }

        // Large MaximumDistance must not overflow squared-distance arithmetic.
        finder.MaximumDistance = int.MaxValue;
        var largeBoundPath = finder.FindPath(start, end, grid, false);
        Assert.That(largeBoundPath, Is.Not.Null);
        Assert.That(largeBoundPath!.Last().X, Is.EqualTo(end.X));
        Assert.That(largeBoundPath!.Last().Y, Is.EqualTo(end.Y));

        // EuclideanDistanceTo matches reference formula across extreme byte coordinates.
        var origin = new Point(0, 0);
        var farCorner = new Point(255, 255);
        var expected = Math.Sqrt(
            Math.Pow(Math.Abs(origin.X - farCorner.X), 2) + Math.Pow(Math.Abs(origin.Y - farCorner.Y), 2));
        Assert.That(origin.EuclideanDistanceTo(farCorner), Is.EqualTo(expected));
    }

    private static byte[,] CreateUniformGrid(int width, int height, byte cost)
    {
        var grid = new byte[width, height];
        for (int x = 0; x < width; x++)
        {
            for (int y = 0; y < height; y++)
            {
                grid[x, y] = cost;
            }
        }

        return grid;
    }

    private static void SurroundWithCost(byte[,] grid, Point center, byte cost)
    {
        for (int dx = -1; dx <= 1; dx++)
        {
            for (int dy = -1; dy <= 1; dy++)
            {
                if (dx == 0 && dy == 0)
                {
                    continue;
                }

                grid[center.X + dx, center.Y + dy] = cost;
            }
        }
    }

    private static int GetFrontierCount(PathFinder finder)
    {
        var field = typeof(PathFinder).GetField("_frontier", BindingFlags.Instance | BindingFlags.NonPublic)!;
        var frontier = (PriorityQueue<Node, (int Cost, int NegativeG, int Ordinal)>)field.GetValue(finder)!;
        return frontier.Count;
    }

    private sealed class CancellingGridNetwork : FullGridNetwork
    {
        private readonly CancellationTokenSource _cts;
        private readonly int _cancelOnCallNumber;
        private int _calls;

        public CancellingGridNetwork(CancellationTokenSource cts, int cancelOnCallNumber)
            : base(allowDiagonals: true)
        {
            this._cts = cts;
            this._cancelOnCallNumber = cancelOnCallNumber;
        }

        public override Node GetNodeAt(Point position)
        {
            if (++this._calls == this._cancelOnCallNumber)
            {
                this._cts.Cancel();
            }

            return base.GetNodeAt(position);
        }
    }
}