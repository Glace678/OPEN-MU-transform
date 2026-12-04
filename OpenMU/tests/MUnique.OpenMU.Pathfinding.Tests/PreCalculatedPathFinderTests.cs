// <copyright file="PreCalculatedPathFinderTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.Tests;

using MUnique.OpenMU.Pathfinding.PreCalculation;

/// <summary>
/// Tests that pre-calculated paths can be followed from start to finish.
/// </summary>
[TestFixture]
public class PreCalculatedPathFinderTests
{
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
}
