// <copyright file="PreCalculatedPathFinderTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.Tests;

using System.Threading;
using MUnique.OpenMU.Pathfinding.PreCalculation;

/// <summary>
/// Tests that pre-calculated paths can be followed from start to finish.
/// </summary>
[TestFixture]
public class PreCalculatedPathFinderTests
{
    private const int FixedSeed = 20260303;
    private const byte WalkableCost = 1;
    private const byte SafezoneBitFlag = 0b1000_0000;

    /// <summary>
    /// Generates a table for a straight corridor and verifies each forward step to a non-zero endpoint.
    /// </summary>
    [Test]
    public void FollowsGeneratedPathToEnd()
    {
        var terrain = new byte[256, 256];
        var walkMap = new bool[256, 256];
        for (var x = 10; x <= 13; x++)
        {
            terrain[x, 15] = 1;
            walkMap[x, 15] = true;
        }

        var first = new Point(10, 15);
        var second = new Point(11, 15);
        var third = new Point(12, 15);
        var last = new Point(13, 15);
        var calculator = new PreCalculator();
        var finder = new PreCalculatedPathFinder(calculator.PreCalcuatePaths(terrain, walkMap, 4));

        Assert.That(finder.FindPath(first, last, terrain, false), Is.EqualTo(new[]
        {
            new PathResultNode(second, first),
            new PathResultNode(third, second),
            new PathResultNode(last, third),
        }));
    }

    /// <summary>
    /// Stops safely if the next-step table has no way to reach its destination.
    /// </summary>
    /// <param name="cycle">Whether incomplete steps form a cycle.</param>
    [TestCase(false)]
    [TestCase(true)]
    public void RejectsMissingOrCyclicSteps(bool cycle)
    {
        var first = new Point(0, 0);
        var second = new Point(1, 0);
        var last = new Point(2, 0);
        var steps = new List<PathInfo> { new(new PointCombination(first, last), second) };
        if (cycle)
        {
            steps.Add(new PathInfo(new PointCombination(second, last), first));
        }

        var finder = new PreCalculatedPathFinder(steps);

        Assert.That(finder.FindPath(first, last, new byte[3, 1], false), Is.Null);
    }

    /// <summary>
    /// Rejects cyclic precalculated steps even when all live terrain tiles are walkable.
    /// </summary>
    [Test]
    public void RejectsCyclicStepsOnWalkableTerrain()
    {
        var terrain = new byte[3, 1];
        terrain[0, 0] = WalkableCost;
        terrain[1, 0] = WalkableCost;
        terrain[2, 0] = WalkableCost;

        var first = new Point(0, 0);
        var second = new Point(1, 0);
        var last = new Point(2, 0);
        var finder = new PreCalculatedPathFinder(new PathInfo[]
        {
            new(new PointCombination(first, last), second),
            new(new PointCombination(second, last), first),
        });

        Assert.That(finder.FindPath(first, last, terrain, false), Is.Null);
    }

    /// <summary>
    /// Rejects paths when live terrain introduces a blocker on an intermediate or target tile.
    /// </summary>
    /// <param name="blockedX">The x coordinate blocked on the live terrain.</param>
    [TestCase(11)]
    [TestCase(12)]
    [TestCase(13)]
    public void RejectsBlockedLiveTerrainSteps(byte blockedX)
    {
        var (terrain, walkMap) = CreateCorridor(32, 32, 10, 13, 15);
        var finder = new PreCalculatedPathFinder(new PreCalculator().PreCalcuatePaths(terrain, walkMap, 4));
        var start = new Point(10, 15);
        var end = new Point(13, 15);

        Assert.That(finder.FindPath(start, end, terrain, false), Is.Not.Null);

        terrain[blockedX, 15] = 0;

        Assert.That(finder.FindPath(start, end, terrain, false), Is.Null);
        Assert.That(finder.FindPath(start, end, terrain, true), Is.Null);
    }

    /// <summary>
    /// Enforces live safezone flags and cost mask rules for both includeSafezone values.
    /// </summary>
    [Test]
    public void EnforcesLiveSafezoneAndCostMaskRules()
    {
        var (terrain, walkMap) = CreateCorridor(32, 32, 10, 13, 15);
        var finder = new PreCalculatedPathFinder(new PreCalculator().PreCalcuatePaths(terrain, walkMap, 4));
        var start = new Point(10, 15);
        var end = new Point(13, 15);

        // Safezone tile with non-zero cost: forbidden when includeSafezone is false, allowed when true.
        terrain[12, 15] = SafezoneBitFlag | WalkableCost;
        Assert.That(finder.FindPath(start, end, terrain, false), Is.Null);
        Assert.That(finder.FindPath(start, end, terrain, true), Has.Count.EqualTo(3));

        // Safezone tile with zero cost: unreachable regardless of includeSafezone.
        terrain[12, 15] = SafezoneBitFlag;
        Assert.That(finder.FindPath(start, end, terrain, false), Is.Null);
        Assert.That(finder.FindPath(start, end, terrain, true), Is.Null);

        // Starting inside a safezone and stepping out onto normal walkable tiles is allowed.
        terrain[12, 15] = WalkableCost;
        terrain[10, 15] = SafezoneBitFlag | WalkableCost;
        var referencePath = new PathFinder(new FullGridNetwork(true)).FindPath(start, end, terrain, false);
        var precalculatedPath = finder.FindPath(start, end, terrain, false);
        Assert.That(referencePath, Is.Not.Null);
        Assert.That(precalculatedPath, Is.Not.Null);
        Assert.That(precalculatedPath, Has.Count.EqualTo(referencePath!.Count));
    }

    /// <summary>
    /// Matches PathFinder when start equals end, including bounds and cancellation checks.
    /// </summary>
    [Test]
    public void MatchesPathFinderWhenStartEqualsEnd()
    {
        var terrain = new byte[16, 16];
        terrain[4, 5] = WalkableCost;
        terrain[6, 7] = SafezoneBitFlag | WalkableCost;

        var precalculated = new PreCalculatedPathFinder(Array.Empty<PathInfo>());
        var reference = new PathFinder(new FullGridNetwork(true));

        foreach (var point in new[] { new Point(4, 5), new Point(6, 7), new Point(0, 0) })
        {
            var expected = reference.FindPath(point, point, terrain, false);
            var actual = precalculated.FindPath(point, point, terrain, false);
            Assert.That(expected, Is.Not.Null.And.Empty);
            Assert.That(actual, Is.Not.Null.And.Empty);
        }

        var outOfBounds = new Point(16, 5);
        Assert.That(reference.FindPath(outOfBounds, outOfBounds, terrain, false), Is.Null);
        Assert.That(precalculated.FindPath(outOfBounds, outOfBounds, terrain, false), Is.Null);

        using var cts = new CancellationTokenSource();
        cts.Cancel();
        var validPoint = new Point(4, 5);
        Assert.That(reference.FindPath(validPoint, validPoint, terrain, false, cts.Token), Is.Null);
        Assert.That(precalculated.FindPath(validPoint, validPoint, terrain, false, cts.Token), Is.Null);
    }

    /// <summary>
    /// Rejects out-of-bounds start, end, and precalculated next steps against live terrain dimensions.
    /// </summary>
    [Test]
    public void RejectsOutOfBoundsCoordinatesAndNextSteps()
    {
        var start = new Point(2, 2);
        var outOfBoundsStep = new Point(10, 2);
        var end = new Point(3, 2);
        var finder = new PreCalculatedPathFinder(new PathInfo[]
        {
            new(new PointCombination(start, end), outOfBoundsStep),
            new(new PointCombination(outOfBoundsStep, end), end),
        });

        var terrain = new byte[6, 6];
        terrain[2, 2] = WalkableCost;
        terrain[3, 2] = WalkableCost;

        Assert.That(finder.FindPath(start, end, terrain, false), Is.Null);
        Assert.That(finder.FindPath(new Point(6, 2), end, terrain, false), Is.Null);
        Assert.That(finder.FindPath(start, new Point(2, 6), terrain, false), Is.Null);
    }

    /// <summary>
    /// Precalculates and validates paths on 64x64 and rectangular grids using a fixed seed.
    /// </summary>
    /// <param name="width">The grid width.</param>
    /// <param name="height">The grid height.</param>
    [TestCase(64, 64)]
    [TestCase(40, 24)]
    public void PreCalculatesNon256SquareAndRectangularGridsWithFixedSeed(int width, int height)
    {
        var random = new Random(FixedSeed);
        var terrain = new byte[width, height];
        var walkMap = new bool[width, height];
        for (int x = 0; x < width; x++)
        {
            for (int y = 0; y < height; y++)
            {
                bool walkable = random.Next(100) >= 20;
                walkMap[x, y] = walkable;
                terrain[x, y] = walkable ? WalkableCost : (byte)0;
            }
        }

        const int range = 3;
        var pathInfos = new PreCalculator().PreCalcuatePaths(terrain, walkMap, range).ToList();
        Assert.That(pathInfos, Is.Not.Empty);

        var finder = new PreCalculatedPathFinder(pathInfos);
        var reference = new PathFinder(new FullGridNetwork(true));

        int verified = 0;
        for (int i = 0; i < 40; i++)
        {
            var info = pathInfos[random.Next(pathInfos.Count)];
            var start = info.Combination.Start;
            var end = info.Combination.End;

            Assert.That(start.X, Is.LessThan(width));
            Assert.That(start.Y, Is.LessThan(height));
            Assert.That(end.X, Is.LessThan(width));
            Assert.That(end.Y, Is.LessThan(height));

            var path = finder.FindPath(start, end, terrain, false);
            var refPath = reference.FindPath(start, end, terrain, false);
            Assert.That(refPath, Is.Not.Null);
            Assert.That(path, Is.Not.Null);
            Assert.That(path![^1].Point, Is.EqualTo(end));
            verified++;
        }

        Assert.That(verified, Is.EqualTo(40));
    }

    /// <summary>
    /// Generates symmetric [-maxDistance, +maxDistance] targets in all directions.
    /// </summary>
    [Test]
    public void PreCalculatesSymmetricTargetBounds()
    {
        const int size = 20;
        const int maxDistance = 4;
        var terrain = new byte[size, size];
        var walkMap = new bool[size, size];
        for (int x = 0; x < size; x++)
        {
            for (int y = 0; y < size; y++)
            {
                terrain[x, y] = WalkableCost;
                walkMap[x, y] = true;
            }
        }

        var center = new Point(10, 10);
        var finder = new PreCalculatedPathFinder(new PreCalculator().PreCalcuatePaths(terrain, walkMap, maxDistance));

        var boundaryTargets = new[]
        {
            new Point(6, 10),
            new Point(14, 10),
            new Point(10, 6),
            new Point(10, 14),
            new Point(6, 6),
            new Point(14, 14),
            new Point(6, 14),
            new Point(14, 6),
        };

        foreach (var target in boundaryTargets)
        {
            var path = finder.FindPath(center, target, terrain, false);
            Assert.That(path, Is.Not.Null, $"Expected symmetric path from {center} to {target}.");
            Assert.That(path![^1].Point, Is.EqualTo(target));
        }

        Assert.That(finder.FindPath(center, new Point(15, 10), terrain, false), Is.Null);
        Assert.That(finder.FindPath(center, new Point(5, 10), terrain, false), Is.Null);
    }

    /// <summary>
    /// Returns an empty sequence without byte underflow when maximumRange is zero or negative at (0, 0).
    /// </summary>
    /// <param name="maximumRange">The non-positive range to test.</param>
    [TestCase(0)]
    [TestCase(-1)]
    public void ReturnsEmptyWhenMaximumRangeIsNonPositiveAtOrigin(int maximumRange)
    {
        var terrain = new byte[8, 8];
        var walkMap = new bool[8, 8];
        terrain[0, 0] = WalkableCost;
        walkMap[0, 0] = true;
        terrain[1, 0] = WalkableCost;
        walkMap[1, 0] = true;

        var paths = new PreCalculator().PreCalcuatePaths(terrain, walkMap, maximumRange).ToList();

        Assert.That(paths, Is.Empty);
    }

    /// <summary>
    /// Validates grid dimension matching and byte-coordinate upper bounds in PreCalculator.
    /// </summary>
    [Test]
    public void ValidatesGridDimensionsInPreCalculator()
    {
        var calculator = new PreCalculator();

        Assert.Throws<ArgumentException>(() =>
            calculator.PreCalcuatePaths(new byte[16, 16], new bool[16, 8], 2));

        Assert.Throws<ArgumentOutOfRangeException>(() =>
            calculator.PreCalcuatePaths(new byte[257, 16], new bool[257, 16], 2));

        Assert.Throws<ArgumentOutOfRangeException>(() =>
            calculator.PreCalcuatePaths(new byte[16, 257], new bool[16, 257], 2));
    }

    private static (byte[,] Terrain, bool[,] WalkMap) CreateCorridor(
        int width,
        int height,
        int startX,
        int endX,
        int y)
    {
        var terrain = new byte[width, height];
        var walkMap = new bool[width, height];
        for (int x = startX; x <= endX; x++)
        {
            terrain[x, y] = WalkableCost;
            walkMap[x, y] = true;
        }

        return (terrain, walkMap);
    }
}
