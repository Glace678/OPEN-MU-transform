// <copyright file="ChaosCastleContext.Arena.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.MiniGames;

using System;
using System.Collections.Concurrent;
using System.Threading;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Pathfinding;
using Nito.Disposables.Internals;

// Arena operations for one runtime; lifecycle and persistence ownership stay with the context.
public sealed partial class ChaosCastleContext
{
    /// <inheritdoc />
    protected override async ValueTask OnTerrainChangingAsync(MiniGameChangeEvent changeEvent)
    {
        await base.OnTerrainChangingAsync(changeEvent).ConfigureAwait(false);
        this.Logger.LogDebug("Terrain changing by event index {0}. Event: {1}, game id {2}", changeEvent.Index,
            this.Definition.Name, (this._gameContext as IGameServerContext)?.Id ?? 0);
        switch (changeEvent.Index)
        {
            case 1:
                this._currentCastleStatus = ChaosCastleStatus.RunningShrinkingStageOne;
                break;
            case 2:
                this._currentCastleStatus = ChaosCastleStatus.RunningShrinkingStageTwo;
                break;
            case 3:
                this._currentCastleStatus = ChaosCastleStatus.RunningShrinkingStageThree;
                break;
            default:
                // no action required
                break;
        }
    }

    /// <inheritdoc />
    protected override async ValueTask OnTerrainChangedAsync(MiniGameChangeEvent changeEvent)
    {
        await base.OnTerrainChangedAsync(changeEvent).ConfigureAwait(false);

        if (changeEvent.TerrainChanges.Any(c => c.TerrainAttribute == TerrainAttributeType.NoGround))
        {
            await this.CheckForFallenUsersAsync().ConfigureAwait(false);
            await this.PullMonstersAsync(changeEvent).ConfigureAwait(false);
        }

        if (changeEvent.Index is >= 1 and <= 3)
        {
            await this.UpdateStateForAllAsync().ConfigureAwait(false);
        }
    }

    private async ValueTask CheckForFallenUsersAsync()
    {
        // Players which are on a terrain without ground, fall down
        await this.ForEachPlayerAsync(this.CheckPlayerPositionAsync).ConfigureAwait(false);
    }

    private async Task CheckPlayerPositionAsync(Player player)
    {
        var position = player.Position;
        var terrainIsWalkable = this.Map.Terrain.WalkMap[position.X, position.Y];
        if (terrainIsWalkable)
        {
            return;
        }

        this.Logger.LogDebug("Player {0} is at a blocked position, it will be killed instantly.", player);
        await player.KillInstantlyAsync().ConfigureAwait(false);
    }

    private async Task SpawnMonstersAsync()
    {
        var requiredMonsters = MaxObjectsCount - this.PlayerCount;

        this.Logger.LogDebug("{0}: Spawning {1} monsters...", this.Definition.Description, requiredMonsters);
        var spawnAreas = this.Map.Definition.MonsterSpawns.AsList();
        this.DropGenerator = new ChaosCastleDropGenerator(this._gameContext, this, requiredMonsters);

        for (var i = 0; i < requiredMonsters && i < spawnAreas.Count; i++)
        {
            var spawnArea = spawnAreas[i];

            if (await this._mapInitializer.InitializeSpawnAsync(i, this.Map, spawnArea, this, this.DropGenerator)
                .ConfigureAwait(false) is Monster monster)
            {
                this._monsters.TryAdd(monster, default);
            }
        }

        this._aliveMonstersCount = this._monsters.Count;
        this.Logger.LogDebug("Monsters created.");
    }

    private async ValueTask PullMonstersAsync(MiniGameChangeEvent changeEvent)
    {
        var changes = changeEvent.TerrainChanges;
        var middle = new Point(
            (byte)((changes.Min(c => c.StartX) + changes.Max(c => c.EndX)) / 2),
            (byte)((changes.Min(c => c.StartY) + changes.Max(c => c.EndY)) / 2));
        foreach (var monster in this._monsters.Keys.OrderBy(m => m.Id))
        {
            if (!monster.IsAlive || this.Map.Terrain.WalkMap[monster.Position.X, monster.Position.Y])
            {
                continue;
            }

            if (this.FindWalkableTarget(monster.Position, middle) is { } target)
            {
                await monster.MoveAsync(target).ConfigureAwait(false);
            }
        }
    }

    private Point? FindWalkableTarget(Point origin, Point center)
    {
        var walkable = this.Map.Terrain.WalkMap;
        for (int distance = 1; distance <= 5; distance++)
        {
            var x = (byte)Math.Clamp(origin.X + (Math.Sign(center.X - origin.X) * distance), 0, 255);
            var y = (byte)Math.Clamp(origin.Y + (Math.Sign(center.Y - origin.Y) * distance), 0, 255);
            if (walkable[origin.X, y])
            {
                return new Point(origin.X, y);
            }

            if (walkable[x, origin.Y])
            {
                return new Point(x, origin.Y);
            }

            if (walkable[x, y])
            {
                return new Point(x, y);
            }
        }

        return null;
    }
}
