// <copyright file="BotNavigator.Travel.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 长途寻路、路径池与短段行走派发。
// 入口：TravelTowardAsync、WalkCachedStepsAsync。
// 协作：共享 BotNavigator.cs 持有的状态和依赖。
// 距离用格；归还寻路器必须保持原有 finally 边界。

namespace MUnique.OpenMU.GameLogic.Bots;

using System.Collections.Concurrent;
using System.Diagnostics.CodeAnalysis;
using System.Threading;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;

internal sealed partial class BotNavigator
{
    /// <summary>Gets the number of available travel pathfinder semaphore permits.</summary>
    internal static int AvailableTravelPathFinderPermits => TravelPathFinderPool.CurrentCount;

    /// <summary>Gets the number of idle pathfinders currently stored in the travel pool.</summary>
    internal static int PooledTravelPathFinderCount => TravelPathFinders.Count;

    /// <summary>
    /// Leases a pooled travel pathfinder, resolves a route across <paramref name="aiGrid"/>, and resets the
    /// pathfinder before returning it to the pool so closed terrain grids and expanded frontiers are released.
    /// </summary>
    /// <param name="start">The starting coordinate.</param>
    /// <param name="destination">The target coordinate.</param>
    /// <param name="aiGrid">The terrain AI grid to search.</param>
    /// <param name="cancellationToken">Token used to cancel pool waiting and path search.</param>
    /// <returns>The resolved path nodes, or <see langword="null"/> if no route was found.</returns>
    internal static async ValueTask<IList<PathResultNode>?> FindTravelPathAsync(
        Point start,
        Point destination,
        byte[,] aiGrid,
        CancellationToken cancellationToken)
    {
        // Observe the navigator's shutdown token while queuing for a shared pathfinder: on disposal the
        // wait is abandoned at once (the OperationCanceledException is expected and handled in
        // SafeEvaluateAsync) instead of holding the tick until a finder frees up.
        await TravelPathFinderPool.WaitAsync(cancellationToken).ConfigureAwait(false);
        PathFinder? finder = null;
        IList<PathResultNode>? path;
        try
        {
            if (!TravelPathFinders.TryTake(out finder))
            {
                finder = CreateTravelPathFinder();
            }

            path = finder.FindPath(start, destination, aiGrid, true, cancellationToken);
        }
        finally
        {
            try
            {
                if (finder is not null)
                {
                    finder.ResetPathFinder();
                    TravelPathFinders.Add(finder);
                }
            }
            finally
            {
                TravelPathFinderPool.Release();
            }
        }

        cancellationToken.ThrowIfCancellationRequested();
        return path;
    }

    /// <summary>
    /// Creates a full-map pathfinder configured for long-distance bot travel.
    /// </summary>
    /// <returns>A configured <see cref="PathFinder"/> instance.</returns>
    internal static PathFinder CreateTravelPathFinder()
    {
        return new PathFinder(new FullGridNetwork(true))
        {
            HeuristicEstimate = TravelHeuristicWeight,
            SearchLimit = TravelSearchLimit,
        };
    }

    private static ConcurrentBag<PathFinder> CreateTravelPathFinderPool()
    {
        var pool = new ConcurrentBag<PathFinder>();
        for (var i = 0; i < TravelPathFinderPoolSize; i++)
        {
            pool.Add(CreateTravelPathFinder());
        }

        return pool;
    }

    /// <summary>
    /// Walks the next stretch towards the destination. A full route is resolved with a heuristic search
    /// (so it goes around walls and out of the town gate) and the first <see cref="StepsPerHop"/> steps are
    /// issued; the remainder is recomputed from the new position on the next tick. The safe zone is allowed
    /// in the path so the bot can leave town.
    /// </summary>
    internal async ValueTask<bool> TravelTowardAsync(
        GameMap map, Point destination, CancellationToken cancellationToken)
    {
        var currentMap = this._player.CurrentMap;
        if (currentMap is null || !ReferenceEquals(currentMap, map))
        {
            this.ResetNavigationState(currentMap);
            return false;
        }

        this.EnsureCurrentMapState(currentMap);
        var position = this._player.Position;

        // Follow the cached route as long as it belongs to the active map, still leads to (roughly) the
        // same destination, the bot is still on it, and the next hop window remains walkable.
        if (this._travelPath is { } cached
            && this._travelPathIndex < cached.Count
            && destination.EuclideanDistanceTo(this._travelPathTarget) <= PathReuseTolerance
            && position.EuclideanDistanceTo(cached[this._travelPathIndex].Point) <= 1.5
            && IsNextHopWalkable(currentMap.Terrain, cached, this._travelPathIndex))
        {
            await this.WalkCachedStepsAsync(currentMap, position).ConfigureAwait(false);
            return ReferenceEquals(this._player.CurrentMap, map);
        }

        this._travelPath = null;
        this._travelPathIndex = 0;
        this._travelPathTarget = default;

        var (path, livePosition) = await this.PlanTravelPathAsync(map, destination, cancellationToken)
            .ConfigureAwait(false);
        if (path is null || path.Count == 0)
        {
            // No route to this ground (e.g. across a river): report it so the navigator picks another one
            // straight away instead of standing still re-issuing an impossible walk.
            this._homingTarget = null;
            return false;
        }

        if (!ReferenceEquals(this._player.CurrentMap, map))
        {
            this.ResetNavigationState(this._player.CurrentMap);
            return false;
        }

        this._navigationMap = map;
        this._travelPath = path;
        this._travelPathIndex = 0;
        this._travelPathTarget = destination;
        await this.WalkCachedStepsAsync(map, livePosition).ConfigureAwait(false);
        return ReferenceEquals(this._player.CurrentMap, map);
    }

    private static bool IsNextHopWalkable(GameMapTerrain terrain, IList<PathResultNode> path, int startIndex)
    {
        var endIndex = Math.Min(path.Count, startIndex + StepsPerHop);
        for (var i = startIndex; i < endIndex; i++)
        {
            var point = path[i].Point;
            if (!terrain.WalkMap[point.X, point.Y] || terrain.AIgrid[point.X, point.Y] == 0)
            {
                return false;
            }
        }

        return true;
    }

    private async ValueTask<(IList<PathResultNode>? Path, Point Position)> PlanTravelPathAsync(
        GameMap map, Point destination, CancellationToken cancellationToken)
    {
        // Observe the navigator's shutdown token while queuing for a shared pathfinder: on disposal the
        // wait is abandoned at once (the OperationCanceledException is expected and handled in
        // SafeEvaluateAsync) instead of holding the tick until a finder frees up.
        await TravelPathFinderPool.WaitAsync(cancellationToken).ConfigureAwait(false);
        PathFinder? finder = null;
        IList<PathResultNode>? path;
        Point livePosition;
        try
        {
            var liveMap = this._player.CurrentMap;
            if (liveMap is null || !ReferenceEquals(liveMap, map))
            {
                this.ResetNavigationState(liveMap);
                return (null, default);
            }

            livePosition = this._player.Position;
            if (!TravelPathFinders.TryTake(out finder))
            {
                finder = CreateTravelPathFinder();
            }

            path = finder.FindPath(livePosition, destination, liveMap.Terrain.AIgrid, true, cancellationToken);
        }
        finally
        {
            try
            {
                if (finder is not null)
                {
                    finder.ResetPathFinder();
                    TravelPathFinders.Add(finder);
                }
            }
            finally
            {
                TravelPathFinderPool.Release();
            }
        }

        cancellationToken.ThrowIfCancellationRequested();
        return (path, livePosition);
    }

    /// <summary>
    /// Issues the next few steps of the cached route (short hops, so the bot can stop and fight between
    /// them) and advances the route cursor only by the number of steps accepted by movement.
    /// </summary>
    private async ValueTask<int> WalkCachedStepsAsync(GameMap map, Point position)
    {
        var path = this._travelPath;
        if (path is null || this._travelPathIndex >= path.Count)
        {
            return 0;
        }

        var startIndex = this._travelPathIndex;
        var stepsCount = Math.Min(path.Count - startIndex, StepsPerHop);
        var steps = new WalkingStep[stepsCount];
        for (var i = 0; i < stepsCount; i++)
        {
            var node = path[startIndex + i];
            var previous = i == 0 ? position : steps[i - 1].To;
            steps[i] = new WalkingStep(previous, node.Point, previous.GetDirectionTo(node.Point));
        }

        var acceptedSteps = await this._player.WalkToWithStepCountAsync(steps[stepsCount - 1].To, steps)
            .ConfigureAwait(false);
        if (!ReferenceEquals(this._player.CurrentMap, map))
        {
            this.ResetNavigationState(this._player.CurrentMap);
            return 0;
        }

        if (ReferenceEquals(this._travelPath, path) && acceptedSteps > 0)
        {
            this._travelPathIndex = Math.Min(path.Count, startIndex + acceptedSteps);
        }

        return acceptedSteps;
    }
}
