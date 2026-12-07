// <copyright file="ChaosCastleContext.Combat.cs" company="MUnique">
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

// Combat operations for one runtime; lifecycle and persistence ownership stay with the context.
public sealed partial class ChaosCastleContext
{
    /// <inheritdoc />
    protected override async ValueTask OnPlayerDiedAsync(object? sender, DeathInformation e)
    {
        await base.OnPlayerDiedAsync(sender, e).ConfigureAwait(false);

        if (e.KillerName is not null && this._gameStates.TryGetValue(e.KillerName, out var playerState))
        {
            playerState.AddScore(PlayerKillPoints);
        }
    }

    /// <inheritdoc />
    protected override async ValueTask OnMonsterDiedAsync(object? sender, DeathInformation e)
    {
        try
        {
            if (sender is not Monster monster || !this._monsters.TryRemove(monster, out _))
            {
                return;
            }

            this._aliveMonstersCount--;
            await base.OnMonsterDiedAsync(sender, e).ConfigureAwait(false);

            if (e.KillerName is not null && this._gameStates.TryGetValue(e.KillerName, out var playerState))
            {
                playerState.AddScore(MonsterKillPoints);
            }

            // There is a 50 % chance, that a died monster explodes and moves players nearby(range 3) by one coordinate.
            if (this._explosionRandom.NextRandomBool(50))
            {
                return;
            }

            var position = monster.Position;
            var playersInRange = monster.CurrentMap.GetAttackablesInRange(position, 3).OfType<Player>();
            foreach (var player in playersInRange)
            {
                await this.MovePlayerByExplosionAsync(player, position).ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Unexpected Error when handling a monster death.");
        }
    }

    // see also BlowObjsFromPoint
    private async ValueTask MovePlayerByExplosionAsync(Player player, Point explosionPosition)
    {
        var playerPosition = player.Position;
        var distance = (int)playerPosition.EuclideanDistanceTo(explosionPosition);
        if (distance > 3)
        {
            return;
        }

        var directionX = this.GetExplosionDirection(playerPosition.X, explosionPosition.X);
        var directionY = this.GetExplosionDirection(playerPosition.Y, explosionPosition.Y);

        for (int i = 0; i < 5; i++)
        {
            var (min, max) = BlowOutDistance[distance];
            var blowX = this._explosionRandom.NextInt(min, max + 1);
            var blowY = this._explosionRandom.NextInt(min, max + 1);
            if (this._explosionRandom.NextRandomBool())
            {
                if (blowX >= max)
                {
                    blowX = max;
                    blowY = min - this._explosionRandom.NextInt(0, 2);
                }
            }
            else if (blowY >= max)
            {
                blowY = max;
                blowX = min - this._explosionRandom.NextInt(0, 2);
            }
            else
            {
                // leave the random values like they are
            }

            blowX = Math.Max(0, blowX);
            blowY = Math.Max(0, blowY);

            var targetX = playerPosition.X + (blowX * directionX);
            var targetY = playerPosition.Y + (blowY * directionY);
            targetX = Math.Max(0, targetX);
            targetX = Math.Min(0xFF, targetX);
            targetY = Math.Max(0, targetY);
            targetY = Math.Min(0xFF, targetY);

            var targetPoint = new Point((byte)targetX, (byte)targetY);
            var moved = await this.SetPlayerPositionAsync(player, targetPoint).ConfigureAwait(false);
            if (moved)
            {
                this.Logger.LogDebug("Player {player} was moved to {targetPoint}.", player, targetPoint);
                await this.CheckPlayerPositionAsync(player).ConfigureAwait(false);
                break;
            }
        }
    }

    private int GetExplosionDirection(byte coordinate, byte origin)
    {
        if (coordinate == origin)
        {
            return this._explosionRandom.NextRandomBool() ? 1 : -1;
        }

        return Math.Sign(coordinate - origin);
    }

    private async ValueTask<bool> SetPlayerPositionAsync(Player player, Point point)
    {
        if (this.Map != player.CurrentMap)
        {
            return false;
        }

        if (player.IsTeleporting)
        {
            return true;
        }

        await player.MoveAsync(point).ConfigureAwait(false);

        return true;
    }

    private bool HasGameEnded()
    {
        var playerCount = this.PlayerCount;
        if (playerCount <= 0)
        {
            this.Logger.LogDebug("Game ended - all players dead. Event: {0}, game id {1}", this.Definition.Name,
                (this._gameContext as IGameServerContext)?.Id ?? 0);
            return true;
        }

        if (playerCount == 1 && this._aliveMonstersCount == 0)
        {
            this.Logger.LogDebug("Game ended - last player remaining. Event: {0}, game id {1}", this.Definition.Name,
                (this._gameContext as IGameServerContext)?.Id ?? 0);
            return true;
        }

        return false;
    }
}
