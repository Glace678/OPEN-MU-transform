// <copyright file="DragonRoarSkillPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Handles the dragon roar skill of the rage fighter class. Additionally to the attacked target, it will hit up to seven additional targets.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.DragonRoarSkillPlugIn_Name),
    Description = nameof(PlugInResources.DragonRoarSkillPlugIn_Description), ResourceType = typeof(PlugInResources))]
[Guid("A797A6AD-AC92-4731-A0FB-D46D4C1DD0DF")]
public class DragonRoarSkillPlugIn : IAreaSkillPlugIn
{
    /// <inheritdoc />
    public virtual short Key => 264;

    /// <summary>
    /// Gets the range around the target, in which additional targets are searched.
    /// </summary>
    protected virtual short Range => 3;

    /// <inheritdoc />
    public async ValueTask AfterTargetGotAttackedAsync(IAttacker attacker, IAttackable target, SkillEntry skillEntry,
        Point targetAreaCenter, HitInfo? hitInfo)
    {
        var extraTargets = target.CurrentMap?
            .GetAttackablesInRange(target.Position, this.Range)
            .Where(attackable =>
                AreaSkillTargetFilter.IsValidSecondaryTarget(attacker, attackable, excludedTarget: target))
            .Take(7)
            .Select(extra => new TrackedTarget(extra, new SkillHitLifetime(extra)))
            .ToList();

        if (extraTargets is null or { Count: 0 } || skillEntry.Skill is not { } skill)
        {
            return;
        }

        var attackerLife = attacker is IAttackable attackableAttacker
            ? new SkillHitLifetime(attackableAttacker)
            : default;
        await ApplyExtraTargetHitsAsync(attacker, attackerLife, extraTargets, skillEntry, skill)
            .ConfigureAwait(false);
    }

    private static async ValueTask ApplyExtraTargetHitsAsync(
        IAttacker attacker,
        SkillHitLifetime attackerLife,
        List<TrackedTarget> extraTargets,
        SkillEntry skillEntry,
        Skill skill)
    {
        int i = 1;
        var hitWeight = skill.NumberOfHitsPerAttack > 1 ? (1.0 / skill.NumberOfHitsPerAttack) : 1.0;
        foreach (var (extraTarget, targetLife) in extraTargets)
        {
            // Preserve the original RNG call order: first three targets 100%, remaining targets 50%.
            if ((i <= 3 || Rand.NextRandomBool())
                && CanContinueAttack(attacker, attackerLife, extraTarget, targetLife))
            {
                var extraHitInfo = await extraTarget.AttackByAsync(attacker, skillEntry, false, hitWeight,
                    skill.NumberOfHitsPerAttack > 1 ? false : null).ConfigureAwait(false);
                if (CanContinueAttack(attacker, attackerLife, extraTarget, targetLife))
                {
                    await extraTarget.TryApplyElementalEffectsAsync(attacker, skillEntry, extraHitInfo)
                        .ConfigureAwait(false);
                }

                for (int hit = 2; hit <= skill.NumberOfHitsPerAttack
                    && CanContinueAttack(attacker, attackerLife, extraTarget, targetLife); hit++)
                {
                    await extraTarget.AttackByAsync(attacker, skillEntry, false, hitWeight,
                        hit == skill.NumberOfHitsPerAttack).ConfigureAwait(false);
                }
            }

            i++;
        }
    }

    private static bool CanContinueAttack(
        IAttacker attacker,
        SkillHitLifetime attackerLife,
        IAttackable target,
        SkillHitLifetime targetLife)
    {
        if (!targetLife.IsCurrent(target) || !target.IsAlive || !target.IsActive() || target.IsAtSafezone())
        {
            return false;
        }

        if (attacker is IAttackable attackableAttacker)
        {
            return attackerLife.IsCurrent(attackableAttacker)
                && attackableAttacker.IsAlive
                && attackableAttacker.IsActive()
                && !attackableAttacker.IsAtSafezone();
        }

        return true;
    }

    private readonly record struct TrackedTarget(IAttackable Target, SkillHitLifetime Lifetime);
}