// <copyright file="ChainLightningSkillPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

using System.Runtime.InteropServices;

using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Handles the chain lightning skill of the summoner class. Additionally to the attacked target, it will hit up to two additional targets.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.ChainLightningSkillPlugIn_Name),
    Description = nameof(PlugInResources.ChainLightningSkillPlugIn_Description),
    ResourceType = typeof(PlugInResources))]
[Guid("298C5FF8-03A2-476B-B064-A59E73DFCEB9")]
public class ChainLightningSkillPlugIn : IAreaSkillPlugIn
{
    /// <inheritdoc />
    public short Key => 215;

    /// <inheritdoc />
    public async ValueTask AfterTargetGotAttackedAsync(IAttacker attacker, IAttackable target, SkillEntry skillEntry,
        Point targetAreaCenter, HitInfo? hitInfo)
    {
        if (skillEntry.Skill is not { } skill)
        {
            return;
        }

        var secondTarget = target.CurrentMap?
            .GetAttackablesInRange(target.Position, 2)
            .Where(attackable => AreaSkillTargetFilter.IsValidSecondaryTarget(attacker, attackable))
            .FirstOrDefault(t => t != target) ?? target;
        var thirdTarget = secondTarget.CurrentMap?
            .GetAttackablesInRange(secondTarget.Position, 2)
            .Where(attackable => AreaSkillTargetFilter.IsValidSecondaryTarget(attacker, attackable))
            .FirstOrDefault(t => t != secondTarget && t != target) ?? secondTarget;

        var observable = attacker as IObservable;
        if (observable is null)
        {
            return;
        }

        var expectedMap = target.CurrentMap;
        var secondLife = new SkillHitLifetime(secondTarget);
        var thirdLife = new SkillHitLifetime(thirdTarget);
        var attackerLife = attacker is IAttackable actor ? new SkillHitLifetime(actor) : default;
        await observable.ForEachWorldObserverAsync<IShowChainLightningPlugIn>(o => o.ShowLightningChainAnimationAsync(
            attacker, skill, [target, secondTarget, thirdTarget]), true).ConfigureAwait(false);

        static bool CanHitDeferredTarget(IAttacker currentAttacker, IAttackable deferredTarget, GameMap? map)
        {
            if (map is null || deferredTarget.CurrentMap != map || !deferredTarget.IsAlive || !deferredTarget.IsActive()
                || deferredTarget.IsAtSafezone())
            {
                return false;
            }

            if (currentAttacker is Player attackerPlayer)
            {
                return attackerPlayer.IsAlive && attackerPlayer.IsActive() && !attackerPlayer.IsAtSafezone()
                    && attackerPlayer.CurrentMap == map;
            }

            return currentAttacker is not IAttackable attackableAttacker || (attackableAttacker.IsAlive
                && attackableAttacker.IsActive() && attackableAttacker.CurrentMap == map);
        }

        DeferredAction.Start(async () =>
        {
            try
            {
                await Task.Delay(300).ConfigureAwait(false);

                // first attack 70 %
                if (secondLife.IsCurrent(secondTarget) && (attacker is not IAttackable a || attackerLife.IsCurrent(a))
                    && CanHitDeferredTarget(attacker, secondTarget, expectedMap))
                {
                    var hit2Info = await secondTarget.AttackByAsync(attacker, skillEntry, false, 0.7).ConfigureAwait(false);
                    if (secondLife.IsCurrent(secondTarget))
                    {
                        await secondTarget.TryApplyElementalEffectsAsync(attacker, skillEntry, hit2Info).ConfigureAwait(false);
                    }
                }

                await Task.Delay(300).ConfigureAwait(false);

                // second attack 50%
                if (thirdLife.IsCurrent(thirdTarget) && (attacker is not IAttackable b || attackerLife.IsCurrent(b))
                    && CanHitDeferredTarget(attacker, thirdTarget, expectedMap))
                {
                    var hit3Info = await thirdTarget.AttackByAsync(attacker, skillEntry, false, 0.5).ConfigureAwait(false);
                    if (thirdLife.IsCurrent(thirdTarget))
                    {
                        await thirdTarget.TryApplyElementalEffectsAsync(attacker, skillEntry, hit3Info).ConfigureAwait(false);
                    }
                }
            }
            catch (Exception ex)
            {
                (attacker as Player)?.Logger.LogError(ex, "Unexpected error during Chain Lightning deferred hits.");
            }
        });
    }
}