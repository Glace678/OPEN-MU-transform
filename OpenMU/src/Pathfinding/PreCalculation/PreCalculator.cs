// <copyright file="PreCalculator.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.PreCalculation;

/// <summary>
/// With this class you can pre-calculate all paths of a given map and save it in a compact way.
/// </summary>
/// <remarks>
/// For more information, see http://www.gamedev.net/page/resources/_/technical/artificial-intelligence/precalculated-pathfinding-revisited-r1939.
/// </remarks>
public class PreCalculator
{
    private const int MaxGridDimension = byte.MaxValue + 1;

    /// <summary>
    /// Pres calcuates the paths from every possible point of the <paramref name="aiGrid" /> to any point of the <paramref name="aiGrid" /> in the <paramref name="maximumRange" />.
    /// </summary>
    /// <param name="aiGrid">The ai grid of the map, which includes the costs of moving to a specific coordinate.</param>
    /// <param name="walkMap">The grid of walkable coordinates of the map.</param>
    /// <param name="maximumRange">The maximum range.</param>
    /// <returns>All calculated path informations.</returns>
    public IEnumerable<PathInfo> PreCalcuatePaths(byte[,] aiGrid, bool[,] walkMap, int maximumRange)
    {
        ArgumentNullException.ThrowIfNull(aiGrid);
        ArgumentNullException.ThrowIfNull(walkMap);

        var width = aiGrid.GetLength(0);
        var height = aiGrid.GetLength(1);
        if (walkMap.GetLength(0) != width || walkMap.GetLength(1) != height)
        {
            throw new ArgumentException("The walk map dimensions must match the AI grid dimensions.", nameof(walkMap));
        }

        if (width > MaxGridDimension || height > MaxGridDimension)
        {
            throw new ArgumentOutOfRangeException(
                nameof(aiGrid),
                $"Grid dimensions ({width}x{height}) cannot exceed {MaxGridDimension}x{MaxGridDimension}.");
        }

        if (maximumRange <= 0 || width == 0 || height == 0)
        {
            return Enumerable.Empty<PathInfo>();
        }

        var resultList = new List<PathInfo>[width];
        Parallel.For(0, width, new ParallelOptions { MaxDegreeOfParallelism = 4 }, x =>
        {
            var network = new FullGridNetwork(true);
            var pathFinder = new PathFinder(network);
            var result = new List<PathInfo>();
            resultList[x] = result;
            for (int y = 0; y < height; y++)
            {
                if (!walkMap[x, y])
                {
                    continue;
                }

                result.AddRange(this.FindPaths(new Point((byte)x, (byte)y), walkMap, aiGrid, pathFinder, maximumRange));
            }
        });

        return resultList.SelectMany(pathInfo => pathInfo);
    }

    private IEnumerable<PathInfo> FindPaths(Point start, bool[,] map, byte[,] aiGrid, IPathFinder pathFinder, int maxDistance)
    {
        var width = aiGrid.GetLength(0);
        var height = aiGrid.GetLength(1);
        if (maxDistance <= 0 || width == 0 || height == 0)
        {
            yield break;
        }

        int fromX = (int)Math.Max((long)start.X - maxDistance, 0);
        int toX = (int)Math.Min((long)start.X + maxDistance, width - 1);
        int fromY = (int)Math.Max((long)start.Y - maxDistance, 0);
        int toY = (int)Math.Min((long)start.Y + maxDistance, height - 1);
        for (int x = fromX; x <= toX; x++)
        {
            for (int y = fromY; y <= toY; y++)
            {
                if (!map[x, y] || (x == start.X && y == start.Y))
                {
                    continue;
                }

                var target = new Point((byte)x, (byte)y);
                var nodes = pathFinder.FindPath(start, target, aiGrid, false);
                if (nodes is { Count: > 0 })
                {
                    yield return new PathInfo(new PointCombination(start, target), nodes[0].Point);
                }
            }
        }
    }
}
