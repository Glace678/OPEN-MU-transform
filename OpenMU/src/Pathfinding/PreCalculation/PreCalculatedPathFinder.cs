// <copyright file="PreCalculatedPathFinder.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.PreCalculation;

using System.Threading;

/// <summary>
/// Path finder which uses pre calculated paths of one specific map.
/// </summary>
public class PreCalculatedPathFinder : IPathFinder
{
    private const byte UnreachableGridNodeValue = 0;
    private const byte SafezoneBitFlag = 0b1000_0000;
    private const byte CostBitMask = 0b0111_1111;

    private readonly IDictionary<PointCombination, Point> _nextSteps;

    /// <summary>
    /// Initializes a new instance of the <see cref="PreCalculatedPathFinder"/> class.
    /// </summary>
    /// <param name="pathInfos">The path infos.</param>
    public PreCalculatedPathFinder(IEnumerable<PathInfo> pathInfos)
    {
        this._nextSteps = pathInfos.ToDictionary(info => info.Combination, info => info.NextStep);
    }

    /// <inheritdoc/>
    public IList<PathResultNode>? FindPath(
        Point start,
        Point end,
        byte[,] terrain,
        bool includeSafezone,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(terrain);

        var width = terrain.GetLength(0);
        var height = terrain.GetLength(1);
        if (cancellationToken.IsCancellationRequested
            || !IsWithinBounds(start, width, height)
            || !IsWithinBounds(end, width, height))
        {
            return null;
        }

        if (start == end)
        {
            return new List<PathResultNode>();
        }

        if (!IsWalkable(terrain, end, includeSafezone))
        {
            return null;
        }

        var result = new List<PathResultNode>();

        // A valid simple path visits each cell at most once. Use the number of map
        // cells as the upper bound so a cycle in the precomputed next-step data
        // (or a truncated table) terminates instead of looping forever.
        var maximumSteps = width * height;
        while (start != end)
        {
            if (cancellationToken.IsCancellationRequested
                || result.Count >= maximumSteps
                || !this._nextSteps.TryGetValue(new PointCombination(start, end), out var nextStep)
                || !IsWithinBounds(nextStep, width, height)
                || !IsWalkable(terrain, nextStep, includeSafezone))
            {
                return null;
            }

            result.Add(new PathResultNode(nextStep, start));
            start = nextStep;
        }

        return result;
    }

    private static bool IsWithinBounds(Point point, int width, int height)
    {
        return point.X < width && point.Y < height;
    }

    private static bool IsWalkable(byte[,] terrain, Point point, bool includeSafezone)
    {
        var value = terrain[point.X, point.Y];
        if (!includeSafezone && (value & SafezoneBitFlag) != 0)
        {
            return false;
        }

        return (value & CostBitMask) != UnreachableGridNodeValue;
    }
}
