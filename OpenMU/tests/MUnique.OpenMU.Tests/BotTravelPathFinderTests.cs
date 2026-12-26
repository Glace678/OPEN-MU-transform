// <copyright file="BotTravelPathFinderTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Unit and regression tests for <see cref="BotNavigator.CreateTravelPathFinder"/>.
/// </summary>
[TestFixture]
public sealed class BotTravelPathFinderTests
{
    private const byte WalkableCost = 1;
    private const byte BlockedTile = 0;
    private const byte SafezoneWalkableTile = 0b1000_0001;
    private const int MapSize = 256;

    private static readonly FieldInfo OrdinalField =
        typeof(PathFinder).GetField("_ordinal", BindingFlags.Instance | BindingFlags.NonPublic)!;

    /// <summary>
    /// Verifies that the travel pathfinder keeps the default Chebyshev heuristic, weight 2, and search limit 20000.
    /// </summary>
    [Test]
    public void CreateTravelPathFinderUsesWeightedChebyshevConfiguration()
    {
        var pathFinder = BotNavigator.CreateTravelPathFinder();

        Assert.That(
            pathFinder.Heuristic.GetType().FullName,
            Is.EqualTo("MUnique.OpenMU.Pathfinding.MaximumDistanceOfXorYHeuristic"));
        Assert.That(pathFinder.HeuristicEstimate, Is.EqualTo(2));
        Assert.That(pathFinder.SearchLimit, Is.EqualTo(20000));
    }

    /// <summary>
    /// Verifies that open-terrain queries take the TryMonotone fast path with zero frontier expansions
    /// and return optimal Chebyshev step counts.
    /// </summary>
    [Test]
    public void OpenTerrainQueryUsesMonotoneFastPathWithOptimalChebyshevSteps()
    {
        var pathFinder = BotNavigator.CreateTravelPathFinder();
        var terrain = CreateOpenTerrain();
        var start = new Point(12, 20);
        var end = new Point(220, 175);

        var path = pathFinder.FindPath(start, end, terrain, includeSafezone: true);

        Assert.That(path, Is.Not.Null);
        var expectedChebyshevSteps = Math.Max(Math.Abs(end.X - start.X), Math.Abs(end.Y - start.Y));
        Assert.That(path!.Count, Is.EqualTo(expectedChebyshevSteps));
        Assert.That((int)OrdinalField.GetValue(pathFinder)!, Is.EqualTo(0));
        AssertValidPath(start, end, path, terrain, includeSafezone: true);
    }

    /// <summary>
    /// Verifies that obstructed 256x256 routes fall back to weighted A*, resolve within SearchLimit,
    /// and avoid all blocked tiles.
    /// </summary>
    [Test]
    public void ObstructedMapResolvesRouteWithinSearchLimit()
    {
        var pathFinder = BotNavigator.CreateTravelPathFinder();
        var terrain = CreateObstructedTerrain();
        var start = new Point(10, 10);
        var end = new Point(240, 240);

        var path = pathFinder.FindPath(start, end, terrain, includeSafezone: true);

        Assert.That(path, Is.Not.Null);
        Assert.That(path!.Count, Is.GreaterThan(0));
        Assert.That((int)OrdinalField.GetValue(pathFinder)!, Is.GreaterThan(0));
        AssertValidPath(start, end, path, terrain, includeSafezone: true);
    }

    /// <summary>
    /// Verifies that the travel pathfinder respects includeSafezone when routing out of a safezone.
    /// </summary>
    [Test]
    public void TravelPathFinderRespectsIncludeSafezoneFlag()
    {
        var pathFinder = BotNavigator.CreateTravelPathFinder();
        var terrain = CreateOpenTerrain();
        for (var x = 50; x < 100; x++)
        {
            for (var y = 50; y < 100; y++)
            {
                terrain[x, y] = SafezoneWalkableTile;
            }
        }

        var start = new Point(60, 60);
        var end = new Point(180, 180);

        var blockedPath = pathFinder.FindPath(start, end, terrain, includeSafezone: false);
        Assert.That(blockedPath, Is.Null);

        var allowedPath = pathFinder.FindPath(start, end, terrain, includeSafezone: true);
        Assert.That(allowedPath, Is.Not.Null);
        var expectedSteps = Math.Max(Math.Abs(end.X - start.X), Math.Abs(end.Y - start.Y));
        Assert.That(allowedPath!.Count, Is.EqualTo(expectedSteps));
        Assert.That((int)OrdinalField.GetValue(pathFinder)!, Is.EqualTo(0));
        AssertValidPath(start, end, allowedPath, terrain, includeSafezone: true);
    }

    private static byte[,] CreateOpenTerrain()
    {
        var terrain = new byte[MapSize, MapSize];
        for (var x = 0; x < MapSize; x++)
        {
            for (var y = 0; y < MapSize; y++)
            {
                terrain[x, y] = WalkableCost;
            }
        }

        return terrain;
    }

    private static byte[,] CreateObstructedTerrain()
    {
        var terrain = CreateOpenTerrain();

        // Add a town-style barrier wall with a safezone gate and scattered 18% obstacles.
        for (var y = 20; y < 180; y++)
        {
            terrain[120, y] = BlockedTile;
        }

        // Safezone gate corridor around the southern end of the wall.
        for (var x = 115; x <= 125; x++)
        {
            for (var y = 180; y < 196; y++)
            {
                terrain[x, y] = SafezoneWalkableTile;
            }
        }

        var random = new Random(20260303);
        for (var x = 0; x < MapSize; x++)
        {
            for (var y = 0; y < MapSize; y++)
            {
                if (x >= 115 && x <= 125 && y >= 180 && y < 196)
                {
                    continue;
                }

                if ((x == 10 && y == 10) || (x == 240 && y == 240))
                {
                    continue;
                }

                if (random.NextDouble() < 0.18)
                {
                    terrain[x, y] = BlockedTile;
                }
            }
        }

        return terrain;
    }

    private static void AssertValidPath(
        Point start,
        Point end,
        IList<PathResultNode> path,
        byte[,] terrain,
        bool includeSafezone)
    {
        var current = start;
        foreach (var step in path)
        {
            Assert.That(step.PreviousPoint, Is.EqualTo(current));
            Assert.That(Math.Abs(step.X - current.X), Is.LessThanOrEqualTo(1));
            Assert.That(Math.Abs(step.Y - current.Y), Is.LessThanOrEqualTo(1));

            var tile = terrain[step.X, step.Y];
            var cost = !includeSafezone && (tile & 0b1000_0000) != 0 ? 0 : tile & 0b0111_1111;
            Assert.That(cost, Is.GreaterThan(0));
            current = step.Point;
        }

        Assert.That(current, Is.EqualTo(end));
    }
}
