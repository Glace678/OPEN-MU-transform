// <copyright file="PathPrefixAllocationTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Observe deterministic tie-breaking and steady-state allocation on real searches.
// Entry: NUnit weighted-grid path prefix tests.
// Collaborators: ScopedGridNetwork, FullGridNetwork and independently warmed PathFinders.
// Invariant: Start and end are fixed and a wall forces the frontier (the fast path cannot pass).

namespace MUnique.OpenMU.Pathfinding.Tests;

/// <summary>Tests the warm caller-owned-buffer search path.</summary>
[TestFixture]
public class PathPrefixAllocationTests
{
    private static readonly Point Start = new(10, 10);
    private static readonly Point End = new(20, 10);

    /// <summary>Verify 10,000 warm searches do not allocate.</summary>
    [Test]
    public void SingleFinderReturnsExactNoAllocationPrefix()
    {
        var grid = CreateGrid();
        var finder = new PathFinder(new ScopedGridNetwork());
        var expected = ExpectedPrefix(grid);
        Verify(finder, grid, expected, 10_000);
    }

    /// <summary>Verify independently warmed workspaces agree under concurrent searches.</summary>
    [Test]
    public async Task SixteenIndependentFindersReturnExactNoAllocationPrefixAsync()
    {
        var grid = CreateGrid();
        var expected = ExpectedPrefix(grid);
        var jobs = Enumerable.Range(0, 16).Select(_ => Task.Run(() =>
            Verify(new PathFinder(new ScopedGridNetwork()), grid, expected, 640))).ToArray();
        await Task.WhenAll(jobs).WaitAsync(TimeSpan.FromSeconds(10)).ConfigureAwait(false);
    }

    private static byte[,] CreateGrid()
    {
        var grid = new byte[32, 32];
        for (var x = 0; x < grid.GetLength(0); x++)
        {
            for (var y = 0; y < grid.GetLength(1); y++)
            {
                grid[x, y] = (byte)(y == 9 ? 2 : 1);
            }
        }

        for (var x = 13; x < 17; x++)
        {
            grid[x, 10] = 0;
        }

        return grid;
    }

    private static PathResultNode[] ExpectedPrefix(byte[,] grid)
        => new PathFinder(new FullGridNetwork(allowDiagonals: true)).FindPath(Start, End, grid, false)!.ToArray();

    private static void Verify(PathFinder finder, byte[,] grid, PathResultNode[] expected, int iterations)
    {
        Span<PathResultNode> output = stackalloc PathResultNode[32];
        var identical = true;
        for (var warm = 0; warm < 512; warm++)
        {
            // Warm the test comparer as well as the search; its first call initializes generic equality.
            identical &= SearchMatches(finder, grid, expected, output);
        }
        var before = GC.GetAllocatedBytesForCurrentThread();
        for (var iteration = 0; iteration < iterations; iteration++)
        {
            identical &= SearchMatches(finder, grid, expected, output);
        }

        var allocated = GC.GetAllocatedBytesForCurrentThread() - before;
        Assert.That(identical, Is.True);
        Assert.That(allocated, Is.Zero);
    }

    private static bool SearchMatches(PathFinder finder, byte[,] grid,
        PathResultNode[] expected, Span<PathResultNode> output)
    {
        var length = finder.FindPathPrefix(Start, End, grid, false, output);
        return length == expected.Length && output[..length].SequenceEqual(expected);
    }
}
