// <copyright file="CombatHandler.SkillSelection.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 技能选取、费用门槛和条件攻击。
// 入口：SelectAttackSkill、SelectBestAffordableSkill。
// 协作：共享 CombatHandler.cs 持有的状态和依赖。
// 技能评分、随机平手和定时条件仍按原顺序检查。

namespace MUnique.OpenMU.GameLogic.Offline;

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;

public sealed partial class CombatHandler
{
    /// <summary>
    /// Calculates the hunting range in tiles from the specified configuration.
    /// </summary>
    /// <param name="config">The configuration.</param>
    /// <returns>The hunting range.</returns>
    public static byte CalculateHuntingRange(IMuHelperSettings? config)
    {
        if (config is null)
        {
            return DefaultRange;
        }

        return (byte)Math.Max(DefaultRange, config.HuntingRange);
    }

    private SkillEntry? SelectAttackSkill()
    {
        if (this._config is null)
        {
            return null;
        }

        // If no skills are configured at all, don't attack - unless the AI is allowed to pick a skill
        // on its own (bots), in which case we fall through to the automatic selection below.
        if (this._config.BasicSkillId == 0
            && this._config.ActivationSkill1Id == 0
            && this._config.ActivationSkill2Id == 0
            && !this._config.AutoSelectBestSkill)
        {
            return null;
        }

        foreach (var slot in this._conditionalSkillSlots)
        {
            var skill = this.EvaluateConditionalSkill(slot);
            if (skill is not null && this.HasEnoughResources(skill))
            {
                return skill;
            }
        }

        if (this._config.BasicSkillId > 0)
        {
            var basicSkill = this._player.SkillList?.GetSkill((ushort)this._config.BasicSkillId);
            if (basicSkill is not null && this.HasEnoughResources(basicSkill))
            {
                return basicSkill;
            }
        }

        // No explicitly configured skill fired: let the AI pick the strongest affordable learned attack
        // skill. This scales with the character's level and mana pool, so higher-level bots naturally cast
        // stronger spells, and drop back to a basic attack (via FallbackBasicAttack) only when out of mana.
        if (this._config.AutoSelectBestSkill)
        {
            return this.SelectBestAffordableSkill();
        }

        return null;
    }

    /// <summary>
    /// Picks the strongest attack skill the character has learned and can currently afford (enough mana
    /// and ability). Only attack skills (direct hit or area damage) are considered; learned skills are
    /// always class-qualified, so this can never cast a skill the class is not entitled to.
    /// </summary>
    private SkillEntry? SelectBestAffordableSkill()
    {
        if (this._tickBestSkillComputed)
        {
            // Computed once per tick: both the attack-range check and the attack itself need it.
            return this._tickBestSkill;
        }

        this._tickBestSkillComputed = true;
        if (this._player.SkillList is not { } skillList)
        {
            return null;
        }

        var ridesFenrir = this.RidesFenrir();
        var candidates = new List<(SkillEntry Entry, float Score)>();
        foreach (var entry in skillList.Skills)
        {
            if (entry.Skill is not { } skill
                || !BotProgression.IsAttackSkill(skill)
                || BotProgression.IsCastleSiegeOnly(skill)
                || (BotProgression.RequiresPet(skill) && !ridesFenrir)
                || skill.Range == 0

                // Same trap as the buffs: a character keeps its skills across a reset but not the level
                // which unlocked them, and the cast is refused deep inside, silently. A single-target
                // skill picked here would simply not go off - the basic attack only steps in when NO
                // skill was selected, not when the selected one fails.
                || !BotProgression.MeetsRequirements(skill, attribute => this._player.Attributes?[attribute])
                || !this.HasEnoughResources(entry))
            {
                continue;
            }

            candidates.Add((entry, this.ScoreSkill(skill)));
        }

        if (candidates.Count == 0)
        {
            this._tickBestSkill = null;
            return null;
        }

        // Among skills which are worth about the same, reach decides. The flat bonus of a skill is added
        // to the character's own damage, so at a few thousand base damage the gap between the strongest
        // spell and the second strongest is a rounding error - while three tiles of range are three tiles
        // whether the character is level 20 or 400. This is what stopped every wizard from fighting at
        // arm's length with Hellfire.
        var bestScore = candidates.Max(c => c.Score);
        return this._tickBestSkill = candidates
            .Where(c => c.Score >= bestScore * EquivalentSkillScoreShare)
            .OrderByDescending(c => c.Entry.Skill!.Range)
            .ThenByDescending(c => c.Entry.Skill!.MasterDefinition is not null)
            .ThenByDescending(c => c.Score)
            .First()
            .Entry;
    }

    /// <summary>
    /// Estimates what one cast of the skill is worth right now: the damage of a single hit, times the
    /// number of hits the skill performs, times the number of monsters an area skill would catch.
    /// <see cref="Skill.AttackDamage"/> alone does not say it - it is a flat bonus added to the
    /// character's base damage, so a skill can carry none at all and still be the strongest thing the
    /// class owns, which is exactly the case for a Rage Fighter's four-hit skills.
    /// </summary>
    private float ScoreSkill(Skill skill)
    {
        var attributes = this._player.Attributes;
        var baseDamage = skill.DamageType switch
        {
            DamageType.Wizardry => attributes?[Stats.MaximumWizBaseDmg] ?? 0,
            DamageType.Curse => attributes?[Stats.MaximumCurseBaseDmg] ?? 0,

            // Only reached when the character actually rides a Fenrir - the skill is filtered out
            // otherwise, because this attribute is derived from the character's own stats and says
            // nothing about whether the pet is there (see RidesFenrir).
            DamageType.Fenrir => attributes?[Stats.FenrirBaseDmg] ?? 0,
            _ => attributes?[Stats.MaximumPhysBaseDmg] ?? 0,
        };

        var perHit = baseDamage + skill.AttackDamage;
        var hits = Math.Max((int)skill.NumberOfHitsPerAttack, 1);
        var targets = BotProgression.IsAreaSkill(skill)
            ? Math.Clamp(this._targetsAroundCurrent, 1, MaxScoredAreaTargets)
            : 1;

        return perHit * hits * targets;
    }

    /// <summary>
    /// Determines whether the character actually rides a Fenrir, which the skills reported by
    /// <see cref="BotProgression.RequiresPet"/> need in order to be worth anything.
    /// </summary>
    private bool RidesFenrir()
        => this._player.Inventory?.GetItem(InventoryConstants.PetSlot) is
        {
            Durability: > 0.0,
            Definition: { Group: FenrirItemGroup, Number: FenrirItemNumber },
        };

    /// <summary>
    /// Evaluates whether the skill in the given slot should fire this tick.
    /// </summary>
    private SkillEntry? EvaluateConditionalSkill(ConditionalSkillSlot slot)
    {
        if (slot.SkillId <= 0)
        {
            return null;
        }

        if (slot.UseTimer && !slot.UseCondition)
        {
            if (slot.TimerIntervalSeconds <= 0)
            {
                return null;
            }

            var now = this._player.UtcNow;
            var secondsSinceLastUse = (now - slot.LastUseTime).TotalSeconds;
            if (secondsSinceLastUse >= slot.TimerIntervalSeconds)
            {
                slot.LastUseTime = now;
                return this._player.SkillList?.GetSkill((ushort)slot.SkillId);
            }

            return null;
        }

        if (slot.UseCondition && !slot.UseTimer)
        {
            int threshold = slot.SubCondition switch
            {
                0 => 2,
                1 => 3,
                2 => 4,
                3 => 5,
                _ => int.MaxValue,
            };

            int monsterCount = slot.ConditionAttacking
                ? this.CountMonstersAttackingPlayer()
                : this._nearbyMonsterCount;

            if (monsterCount >= threshold)
            {
                return this._player.SkillList?.GetSkill((ushort)slot.SkillId);
            }
        }

        return null;
    }

    /// <summary>
    /// Checks that the player has enough mana AND ability (AG) to cast the skill.
    /// Both resources are consumed by skills via <see cref="Skill.ConsumeRequirements"/>.
    /// </summary>
    private bool HasEnoughResources(SkillEntry? skillEntry)
    {
        if (skillEntry?.Skill is not { } skill || this._player.Attributes is null)
        {
            return true;
        }

        foreach (var requirement in skill.ConsumeRequirements)
        {
            int required = this._player.GetRequiredValue(requirement, skillEntry);
            if (this._player.Attributes[requirement.Attribute] < required)
            {
                return false;
            }
        }

        return true;
    }

    private List<int> GetConfiguredComboSkillIds()
    {
        var ids = new List<int>();
        if (this._config is not null)
        {
            if (this._config.BasicSkillId > 0)
            {
                ids.Add(this._config.BasicSkillId);
            }

            if (this._config.ActivationSkill1Id > 0)
            {
                ids.Add(this._config.ActivationSkill1Id);
            }

            if (this._config.ActivationSkill2Id > 0)
            {
                ids.Add(this._config.ActivationSkill2Id);
            }
        }

        return ids;
    }

    private byte GetEffectiveAttackRange()
    {
        if (this._config is null)
        {
            return DefaultRange;
        }

        List<int> skillIds;
        if (this._config.UseCombo)
        {
            skillIds = this.GetConfiguredComboSkillIds();
        }
        else
        {
            skillIds = this._config.BasicSkillId > 0 ? [this._config.BasicSkillId] : [];
        }

        if (skillIds.Count > 0)
        {
            var ranges = skillIds
                .Select(id => this._player.SkillList?.GetSkill((ushort)id)?.Skill?.Range ?? 0)
                .Where(r => r > 0)
                .ToList();

            if (ranges.Count > 0)
            {
                return (byte)ranges.Min();
            }
        }

        // Bots have no configured skill IDs but auto-select their attack skill; use the range of the skill
        // they would actually cast now, so ranged casters attack from a distance instead of closing to melee.
        if (this._config.AutoSelectBestSkill
            && this.SelectBestAffordableSkill()?.Skill?.Range is { } autoRange
            && autoRange > 0)
        {
            return (byte)autoRange;
        }

        if (this._player.Attributes is { } attributes
            && (attributes[Stats.IsBowEquipped] > 0 || attributes[Stats.IsCrossBowEquipped] > 0))
        {
            return BowRange;
        }

        return DefaultRange;
    }
}
