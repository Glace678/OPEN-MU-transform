// <copyright file="AttackableExtensions.DamageBudget.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Apply mode-specific Solo Tides combat limits.
// Entry: CalculateDamageAsync.
// Collaborators: Tide NPC and player profile budgets.
// Invariant: Dispatch preserves precedence and applies at most one budget.
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;

/// <summary>Apply mode-specific Solo Tides combat limits.</summary>
public static partial class AttackableExtensions
{
    private static int ApplySoloTidesDamageBudget(
        IAttacker attacker,
        IAttackable defender,
        Player? attackerPlayer,
        SkillEntry? skill,
        bool isPvp,
        bool isCombo,
        int damage)
    {
        if (isPvp && SoloTides.IsEnabled(attackerPlayer!.GameContext.Configuration))
        {
            return SoloTidesWorldBudget.CompactPlayerVersusPlayerHit(
                damage, defender.Attributes[Stats.MaximumHealth], defender.Attributes[Stats.MaximumShield]);
        }

        if (defender is Player && attacker is Monster worldAttacker)
        {
            return ApplyIncomingTideBudget(worldAttacker, defender, damage);
        }

        if (defender is not Monster tideTarget
            || (attackerPlayer is null && attacker is not Monster { SummonedBy: not null }))
        {
            return damage;
        }

        return ApplyOutgoingTideBudget(attacker, attackerPlayer, tideTarget, skill, isCombo, damage);
    }

    private static int ApplyIncomingTideBudget(Monster attacker, IAttackable defender, int damage)
    {
        if (attacker.WorldBudget is { } budget)
        {
            return SoloTidesWorldBudget.CompactIncomingHit(
                damage,
                defender.Attributes[Stats.MaximumHealth],
                budget.Elite,
                budget.Boss);
        }

        if (attacker.FinaleBudget is { IsFinalBoss: true })
        {
            return SoloTidesWorldBudget.CompactIncomingHit(
                damage, defender.Attributes[Stats.MaximumHealth], false, true);
        }

        if (attacker.EventBudget is not { } eventBudget)
        {
            return damage;
        }

        return SoloTidesWorldBudget.CompactIncomingHit(
            damage,
            defender.Attributes[Stats.MaximumHealth],
            !eventBudget.Heavy,
            eventBudget.Heavy);
    }

    private static int ApplyOutgoingTideBudget(
        IAttacker attacker,
        Player? attackerPlayer,
        Monster target,
        SkillEntry? skill,
        bool isCombo,
        int damage)
    {
        if (target.StarterBudget is not null)
        {
            var level = attacker.Attributes[Stats.Level];
            return skill is null && !isCombo && attacker is Player
                ? SoloTidesStarterBudget.CompactBasicHit(damage, level)
                : SoloTidesWorldBudget.CompactHit(damage, 13 + (0.82 * Math.Clamp(level, 1, 40)));
        }

        if (target.WorldBudget.HasValue || target.FinaleBudget is { IsFinalBoss: true })
        {
            var level = attackerPlayer?.Level ?? attacker.Attributes[Stats.Level];
            return SoloTidesWorldBudget.CampaignHit(damage, level, SoloTidesWorldBudget.ActionCadence(attackerPlayer));
        }

        return target.EventBudget is { } eventBudget
            ? SoloTidesWorldBudget.CompactHit(damage, eventBudget.DamageCeiling)
            : damage;
    }
}
