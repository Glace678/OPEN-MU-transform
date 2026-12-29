// <copyright file="PushTargetSkillHelper.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Shared push-back implementation for mastery area skills that may push a target up to 2 squares away.
/// </summary>
internal static class PushTargetSkillHelper
{
    /// <summary>
    /// Attempts to push the <paramref name="target"/> up to 2 squares away from the <paramref name="attacker"/>
    /// based on <see cref="Stats.MasteryMoveTargetChance"/>.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    /// <param name="target">The target.</param>
    /// <returns>A <see cref="ValueTask"/> representing the asynchronous operation.</returns>
    internal static async ValueTask TryPushTargetAsync(IAttacker attacker, IAttackable target)
    {
        if (!target.IsAlive
            || target is not IMovable movableTarget
            || target.CurrentMap is not { } currentMap
            || !Rand.NextRandomBool(attacker.Attributes[Stats.MasteryMoveTargetChance]))
        {
            return;
        }

        var startingPoint = attacker.Position;
        var currentTarget = target.Position;
        var direction = startingPoint.GetDirectionTo(currentTarget);
        if (direction == Direction.Undefined)
        {
            direction = (Direction)Rand.NextInt(1, 9);
        }

        for (int i = 0; i < 2; i++)
        {
            var nextTarget = currentTarget.CalculateTargetPoint(direction);
            if (!currentMap.Terrain.WalkMap[nextTarget.X, nextTarget.Y]
                || (target is NonPlayerCharacter && currentMap.Terrain.SafezoneMap[nextTarget.X, nextTarget.Y]))
            {
                // Avoid pushing targets into unreachable cells, through walls, or monsters into safe zones.
                break;
            }

            currentTarget = nextTarget;
        }

        await movableTarget.MoveAsync(currentTarget).ConfigureAwait(false);
    }
}
