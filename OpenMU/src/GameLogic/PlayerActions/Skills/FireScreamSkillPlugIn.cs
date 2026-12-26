// <copyright file="FireScreamSkillPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Handles the fire scream skill of the dark lord class. Based on a chance, it does an additional damage (explosion) to any targets in a radius which origin is the target itself.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.FireScreamSkillPlugIn_Name),
    Description = nameof(PlugInResources.FireScreamSkillPlugIn_Description), ResourceType = typeof(PlugInResources))]
[Guid("7E2F9B4A-D6C1-4F8E-A3B5-21E8C7F9D541")]
public class FireScreamSkillPlugIn : IAreaSkillPlugIn
{
    private static readonly TimeSpan ExplosionDelay = TimeSpan.FromMilliseconds(100);

    /// <inheritdoc />
    public short Key => 78;

    private short Radius => 2;

    /// <inheritdoc />
    public async ValueTask AfterTargetGotAttackedAsync(IAttacker attacker, IAttackable target, SkillEntry skillEntry,
        Point targetAreaCenter, HitInfo? hitInfo)
    {
        if (hitInfo is not { } hit || !Rand.NextRandomBool(0.3))
        {
            return;
        }

        var attackDamage = hit.HealthDamage + hit.ShieldDamage;
        var explosionDamage = attackDamage / 10;
        if (explosionDamage < 1)
        {
            return;
        }

        bool FilterTarget(IAttackable attackable)
        {
            if (attackable == attacker || !attackable.IsAlive || attackable.IsAtSafezone())
            {
                return false;
            }

            if (attackable is Monster { SummonedBy: null } or Destructible)
            {
                return true;
            }

            if (attackable is Monster { SummonedBy: not null } summoned)
            {
                return FilterTarget(summoned.SummonedBy);
            }

            if (attackable is Player { DuelRoom.State: DuelState.DuelStarted } targetPlayer
                && attacker is Player { DuelRoom.State: DuelState.DuelStarted } duelPlayer
                && targetPlayer.DuelRoom == duelPlayer.DuelRoom
                && targetPlayer.DuelRoom.IsDuelist(targetPlayer) && targetPlayer.DuelRoom.IsDuelist(duelPlayer))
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

        var expectedMap = target.CurrentMap;
        var explosionTargets = expectedMap?
            .GetAttackablesInRange(target.Position, this.Radius)
            .Where(a => a.GetDistanceTo(target) <= this.Radius)
            .Where(FilterTarget)
            .Select(a => new TrackedTarget(a, new SkillHitLifetime(a)))
            .ToList() ?? [];
        if (explosionTargets.Count == 0 || expectedMap is null)
        {
            return;
        }

        var attackerLife = attacker is IAttackable attackableAttacker
            ? new SkillHitLifetime(attackableAttacker)
            : default;
        var timeProvider = attacker is Player attackerPlayer ? attackerPlayer.TimeProvider : TimeProvider.System;
        await ApplyExplosionAsync(attacker, attackerLife, expectedMap, explosionTargets, explosionDamage, timeProvider)
            .ConfigureAwait(false);
    }

    private static async ValueTask ApplyExplosionAsync(
        IAttacker attacker,
        SkillHitLifetime attackerLife,
        GameMap expectedMap,
        List<TrackedTarget> explosionTargets,
        uint explosionDamage,
        TimeProvider timeProvider)
    {
        // Delay the explosion a little bit, so the client can show the hit values staggered
        await Task.Delay(ExplosionDelay, timeProvider).ConfigureAwait(false);

        if (!CanAttackerApplyExplosion(attacker, attackerLife, expectedMap))
        {
            return;
        }

        foreach (var (explosionTarget, targetLife) in explosionTargets)
        {
            if (!CanAttackerApplyExplosion(attacker, attackerLife, expectedMap))
            {
                return;
            }

            if (targetLife.IsCurrent(explosionTarget)
                && explosionTarget.IsActive()
                && explosionTarget.IsAlive
                && !explosionTarget.IsAtSafezone()
                && explosionTarget.CurrentMap == expectedMap)
            {
                // Resort to the bleeding damage method which has DamageAttributes.Undefined.
                await explosionTarget.ApplyBleedingDamageAsync(attacker, explosionDamage).ConfigureAwait(false);
            }
        }
    }

    private static bool CanAttackerApplyExplosion(
        IAttacker attacker,
        SkillHitLifetime attackerLife,
        GameMap expectedMap)
    {
        if (attacker is IAttackable attackableAttacker)
        {
            return attackerLife.IsCurrent(attackableAttacker)
                && attackableAttacker.IsAlive
                && attackableAttacker.IsActive()
                && !attackableAttacker.IsAtSafezone()
                && attackableAttacker.CurrentMap == expectedMap;
        }

        return true;
    }

    private readonly record struct TrackedTarget(IAttackable Target, SkillHitLifetime Lifetime);
}