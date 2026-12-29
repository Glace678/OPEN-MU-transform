// <copyright file="AreaSkillTargetFilter.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.NPC;

/// <summary>
/// Shared secondary-target hostility filter for area skill plugins.
/// </summary>
internal static class AreaSkillTargetFilter
{
    /// <summary>
    /// Determines whether <paramref name="attackable"/> is a valid hostile secondary target
    /// for <paramref name="attacker"/>.
    /// </summary>
    /// <param name="attacker">The attacking entity.</param>
    /// <param name="attackable">The candidate secondary target.</param>
    /// <param name="excludedTarget">An optional target to exclude (for example, the primary target).</param>
    /// <returns>
    /// <see langword="true"/> if the candidate can be hit as a secondary target; otherwise, <see langword="false"/>.
    /// </returns>
    public static bool IsValidSecondaryTarget(
        IAttacker attacker,
        IAttackable attackable,
        IAttackable? excludedTarget = null)
    {
        if ((excludedTarget is not null && attackable == excludedTarget)
            || attackable == attacker
            || !attackable.IsAlive
            || attackable.IsAtSafezone())
        {
            return false;
        }

        if (attackable is Monster { SummonedBy: null } or Destructible)
        {
            return true;
        }

        if (attackable is Monster { SummonedBy: not null } summoned)
        {
            return IsValidSecondaryTarget(attacker, summoned.SummonedBy, excludedTarget);
        }

        if (attackable is Player { DuelRoom.State: DuelState.DuelStarted } targetPlayer
            && attacker is Player { DuelRoom.State: DuelState.DuelStarted } duelPlayer
            && targetPlayer.DuelRoom == duelPlayer.DuelRoom
            && targetPlayer.DuelRoom.IsDuelist(targetPlayer)
            && targetPlayer.DuelRoom.IsDuelist(duelPlayer))
        {
            return true;
        }

        if (attackable is Player { GuildWarContext: { State: GuildWarState.Started } targetWarContext }
            && attacker is Player { GuildWarContext: { State: GuildWarState.Started } attackerWarContext }
            && targetWarContext.Score == attackerWarContext.Score
            && targetWarContext.Team != attackerWarContext.Team)
        {
            return true;
        }

        return false;
    }
}
