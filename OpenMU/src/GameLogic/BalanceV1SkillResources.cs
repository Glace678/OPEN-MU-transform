// <copyright file="BalanceV1SkillResources.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// BalanceV1 的技能资源消耗与冷却规则。
// BalanceV1SkillResources 的技能规则接口
// 与战斗出招、属性和数值规则协作。
// 保持技能编号和资源消耗的量纲。

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Opt-in AP budgets for reviewed, learned Season 6 routine attacks only.</summary>
public static class BalanceV1SkillResources
{
    private const double ReserveHorizonSeconds = 120;

    /// <summary>Identifies the four reviewed routine skill IDs, not a blanket physical/area category.</summary>
    /// <param name="number">The live skill number.</param>
    /// <returns>Whether the base skill has an explicitly reviewed resource contract.</returns>
    public static bool IsReviewedRoutineSkill(short number) => number is 43 or 52 or 55 or 262;

    /// <summary>Gets a routine AP budget without granting a skill or changing its MP requirement.</summary>
    /// <param name="attacker">The resource owner.</param>
    /// <param name="requirement">The original consume requirement.</param>
    /// <param name="entry">The actual learned skill entry.</param>
    /// <param name="cost">The positive base AP cost before existing reductions.</param>
    /// <returns>Whether this exact live contract has an opt-in resource rule.</returns>
    public static bool TryGetAbilityCost(IAttacker attacker, AttributeRequirement requirement, SkillEntry? entry,
        out int cost)
    {
        cost = 0;
        if (requirement.Attribute != Stats.CurrentAbility
            || entry?.Skill is not { MasterDefinition: null, DamageType: DamageType.Physical } skill
            || entry.Level != 0
            || attacker is not Player { Attributes: { } attributes,
                SelectedCharacter.CharacterClass: { } characterClass } player)
        {
            return false;
        }

        // Explicit IDs/types/costs reject non-allowlisted skills in O(1) before any collection scan.
        var contract = skill.Number switch
        {
            43 when characterClass.Number is 6 or 7 => (SkillType.DirectHit, Hits: 1, Mana: 15, Ability: 12),
            52 when characterClass.Number is 8 or 10 or 11 => (SkillType.AreaSkillAutomaticHits, Hits: 1, Mana: 7,
                Ability: 9),
            55 when characterClass.Number is 12 or 13 => (SkillType.AreaSkillAutomaticHits, Hits: 1, Mana: 15,
                Ability: 20),
            262 when characterClass.Number is 24 or 25 => (SkillType.DirectHit, Hits: 4, Mana: 15, Ability: 20),
            _ => default,
        };
        if (contract.Ability == 0
            || skill.SkillType != contract.Item1
            || skill.NumberOfHitsPerAttack != contract.Hits
            || requirement.MinimumValue != contract.Ability)
        {
            return false;
        }

        var configuration = player.GameContext.Configuration;
        if (!BalanceV1.IsEnabled(configuration)
            || SoloBalance.IsEnabled(configuration)
            || !ReferenceEquals(player.SkillList?.GetSkill((ushort)skill.Number), entry)
            || !configuration.Skills.Contains(skill)
            || !skill.QualifiedCharacters.Contains(characterClass)
            || !HasMatchingConsumeRequirements(skill.ConsumeRequirements, requirement, contract.Mana)
            || !MeetsSkillRequirements(skill.Requirements, attributes))
        {
            return false;
        }

        var maximum = attributes[Stats.MaximumAbility];
        var recovery =
            ((maximum * attributes[Stats.AbilityRecoveryMultiplier]) + attributes[Stats.AbilityRecoveryAbsolute])
            / Stats.AbilityRegeneration.Interval.TotalSeconds;
        if (!float.IsFinite(maximum) || maximum <= 0 || !double.IsFinite(recovery) || recovery < 0)
        {
            return false;
        }

        // At one cast/second the net drain is at most half a full AP pool per minute.
        var budget = Math.Max(1, Math.Floor(recovery + (maximum / ReserveHorizonSeconds)));
        cost = (int)Math.Min(contract.Ability, budget);
        return true;
    }

    private static bool HasMatchingConsumeRequirements(
        ICollection<AttributeRequirement> consumeRequirements,
        AttributeRequirement requirement,
        int expectedMana)
    {
        if (consumeRequirements.Count != 2)
        {
            return false;
        }

        var containsRequirement = false;
        var abilityCount = 0;
        var matchingManaCount = 0;
        foreach (var entry in consumeRequirements)
        {
            if (EqualityComparer<AttributeRequirement>.Default.Equals(entry, requirement))
            {
                containsRequirement = true;
            }

            if (entry.Attribute == Stats.CurrentAbility)
            {
                abilityCount++;
            }
            else if (entry.Attribute == Stats.CurrentMana && entry.MinimumValue == expectedMana)
            {
                matchingManaCount++;
            }
        }

        return containsRequirement && abilityCount == 1 && matchingManaCount == 1;
    }

    private static bool MeetsSkillRequirements(
        ICollection<AttributeRequirement> requirements,
        AttributeSystem attributes)
    {
        if (requirements.Count == 0)
        {
            return true;
        }

        foreach (var skillRequirement in requirements)
        {
            if (attributes[skillRequirement.Attribute] < skillRequirement.MinimumValue)
            {
                return false;
            }
        }

        return true;
    }
}
