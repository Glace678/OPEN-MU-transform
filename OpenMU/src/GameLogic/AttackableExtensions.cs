// <copyright file="AttackableExtensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 攻击系统共享的命中、目标限制、技能属性与经验计算接口。
// 入口：CalculateHitChance、EnsureSkillAttributes、CalculateBaseExperience。
// Damage 分部结算伤害，Effects 分部处理元素及魔法效果。
// 旧数值路径与 BalanceV1 共存，不可交换属性读写或随机采样时序。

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

/// <summary>
/// Extensions for <see cref="IAttackable"/>s. Contains the damage calculation.
/// </summary>
public static partial class AttackableExtensions
{
    private const short ExplosionMagicEffectNumber = 75;   // 0x4B

    private const short StunnedMagicEffectNumber = 61;     // 0x3D

    private static readonly IDictionary<AttributeDefinition, AttributeDefinition> ReductionModifiers =
        new Dictionary<AttributeDefinition, AttributeDefinition>
        {
            { Stats.CurrentMana, Stats.ManaUsageReduction },
            { Stats.CurrentAbility, Stats.AbilityUsageReduction },
        };

    extension(IAttackable attackable)
    {
        /// <summary>
        /// Gets a value indicating whether this instance is a summoned monster.
        /// </summary>
        public bool IsSummonedMonster => attackable is Monster { SummonedBy: not null };
    }

    /// <summary>
    /// Determines whether an attack is blocked because the target or the player attacker is in a safezone.
    /// </summary>
    /// <param name="target">The attack target.</param>
    /// <param name="attacker">The attacker.</param>
    /// <returns><c>true</c>, if the attack is blocked; otherwise, <c>false</c>.</returns>
    public static bool IsAttackBlockedBySafezone(this IAttackable target, IAttacker attacker)
    {
        if (target.IsAtSafezone())
        {
            return true;
        }

        var attackerPlayer = attacker as Player ?? (attacker as IPlayerSurrogate)?.Owner;
        return attackerPlayer?.IsAtSafezone() is true;
    }

    /// <summary>
    /// Checks if the target can be attacked by the player, based on the target restrictions of the skill.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="player">The player.</param>
    /// <param name="skill">The skill.</param>
    /// <returns><c>True</c>, if the target can be attacked; Otherwise, <c>false</c>.</returns>
    public static bool CheckSkillTargetRestrictions(this IAttackable target, Player player, Skill skill)
    {
        var result = true;
        if (skill.TargetRestriction == SkillTargetRestriction.Self && target != player)
        {
            player.Logger.LogWarning($"Player '{player.Name}' tried to perform Skill '{skill.Name}' on target '{target}', but the skill is restricted to himself.");
            result = false;
        }
        else if (skill.TargetRestriction == SkillTargetRestriction.Party && target != player
            && target is IPartyMember partyMember && (player.Party is null || !player.Party.PartyList.Contains(
            partyMember)))
        {
            player.Logger.LogWarning($"Player '{player.Name}' tried to perform Skill '{skill.Name}' on target '{target}', but the skill is restricted to his party.");
            result = false;
        }
        else if (skill.TargetRestriction == SkillTargetRestriction.Player && target is not Player
            && target is Monster { SummonedBy: null })
        {
            player.Logger.LogWarning($"Player '{player.Name}' tried to perform Skill '{skill.Name}' on target '{target}', but the skill is restricted to players.");
            result = false;
        }
        else
        {
            // everything fine
        }

        return result;
    }

    /// <summary>Moves the target randomly.</summary>
    /// <param name="target">The target.</param>
    public static async ValueTask MoveRandomlyAsync(this IAttackable target)
    {
        if (target is IMovable movable && target.CurrentMap is { } map)
        {
            var terrain = map.Terrain;
            var newX = target.Position.X + Rand.NextInt(-1, 2);
            var newY = target.Position.Y + Rand.NextInt(-1, 2);
            var isNewXAllowed = newX is >= byte.MinValue and <= byte.MaxValue;
            var isNewYAllowed = newY is >= byte.MinValue and <= byte.MaxValue;
            if (isNewXAllowed && isNewYAllowed && terrain.AIgrid[newX, newY] == 1)
            {
                await movable.MoveAsync(new Point((byte)newX, (byte)newY)).ConfigureAwait(false);
            }
        }
    }

    /// <summary>
    /// Gets the required value of the <see cref="AttributeRequirement"/>.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    /// <param name="attributeRequirement">The attribute requirement, e.g. of a skill.</param>
    /// <param name="skillEntry">The skill entry, if there is one.</param>
    /// <returns>The required value.</returns>
    public static int GetRequiredValue(this IAttacker attacker, AttributeRequirement attributeRequirement,
        SkillEntry? skillEntry = null)
    {
        var modifier = 1.0f;
        if (ReductionModifiers.TryGetValue(
                attributeRequirement.Attribute ?? throw Error.NotInitializedProperty(attributeRequirement, nameof(
                    attributeRequirement.Attribute)),
                out var reductionAttribute))
        {
            modifier -= attacker.Attributes[reductionAttribute];
        }

        var extraCost = 0;
        if (attributeRequirement.Attribute == Stats.CurrentMana)
        {
            if (skillEntry?.Level > 0)
            {
                extraCost += (int)(attributeRequirement.MinimumValue * MasterSkillExtensions.CalculateManaRateValue(
                    skillEntry.Level));
            }

            if (skillEntry?.EnsureSkillAttributes(attacker.Attributes) is { } skillAttributes)
            {
                extraCost += (int)skillAttributes[Stats.SkillExtraManaCost];
            }
        }

        var sanitizedModifier = Math.Clamp(float.IsFinite(modifier) ? modifier : 1f, 0f, 1f);
        if (BalanceV1SkillResources.TryGetAbilityCost(attacker, attributeRequirement, skillEntry,
            out var routineAbilityCost))
        {
            // A positive reviewed AP cost remains positive even with stacked reduction effects.
            return Math.Max(1, (int)(routineAbilityCost * sanitizedModifier));
        }

        return Math.Max(0, (int)((attributeRequirement.MinimumValue + extraCost) * sanitizedModifier));
    }

    /// <summary>
    /// Calculates the base experience for a killed target object.
    /// </summary>
    /// <param name="killedObject">The killed target object.</param>
    /// <param name="killerLevel">The level of the killer.</param>
    /// <returns>The calculated base experience.</returns>
    public static double CalculateBaseExperience(this IAttackable killedObject, float killerLevel)
    {
        if (killedObject.IsSummonedMonster)
        {
            // Summoned monsters should not yield experience.
            return 0;
        }

        var targetLevel = killedObject.Attributes[Stats.Level];
        var tempExperience = (targetLevel + 25) * targetLevel / 3.0;

        if (killerLevel > targetLevel + 10)
        {
            tempExperience *= (targetLevel + 10) / killerLevel;
        }

        if (killedObject.Attributes[Stats.Level] >= 65)
        {
            tempExperience += (targetLevel - 64) * (targetLevel / 4);
        }

        return Math.Max(tempExperience, 0) * 1.25;
    }

    /// <summary>Calculates a kill reward using the active configuration's experience rules.</summary>
    /// <param name="killedObject">The killed target object.</param>
    /// <param name="killerRank">The killer's content rank or legacy level.</param>
    /// <param name="configuration">The active game configuration.</param>
    /// <returns>The base experience before experience rates.</returns>
    public static double CalculateBaseExperience(this IAttackable killedObject, double killerRank,
        GameConfiguration configuration)
    {
        if (!BalanceV1.IsEnabled(configuration))
        {
            return killedObject.CalculateBaseExperience((float)killerRank);
        }

        if (killedObject.IsSummonedMonster)
        {
            return 0;
        }

        var monsterNumber = killedObject is NonPlayerCharacter npc ? npc.Definition.Number : (short)-1;
        return BalanceV1.CalculateKillExperience(BalanceV1ContentRank.ResolveRank(killedObject), monsterNumber,
            killerRank);
    }

    /// <summary>
    /// Ensures the skill attributes of the specified skill entry are set up.
    /// </summary>
    /// <param name="skillEntry">The skill entry.</param>
    /// <param name="attackerSystem">The attacker's attribute system.</param>
    /// <returns>The skill attributes.</returns>
    public static IAttributeSystem? EnsureSkillAttributes(this SkillEntry skillEntry, IAttributeSystem attackerSystem)
    {
        var skillAttributes = skillEntry.Attributes;
        if (skillAttributes is not null)
        {
            return skillAttributes;
        }

        if (skillEntry.Skill is not { } skill)
        {
            return skillAttributes;
        }

        var current = skill;
        while (current is not null && current.AttributeRelationships.Count == 0)
        {
            current = current.MasterDefinition?.ReplacedSkill;
        }

        if (current is null)
        {
            return null;
        }

        return CreateSkillAttributes(skillEntry, current, attackerSystem);
    }

    private static IAttributeSystem CreateSkillAttributes(
        SkillEntry skillEntry,
        Skill firstSkillWithRelationships,
        IAttributeSystem attackerSystem)
    {
        var skillAttributes = skillEntry.Attributes = new AttributeSystem([], [], []);
        var levelElement = new SimpleElement(skillEntry.Level, AggregateType.AddRaw);
        skillEntry.PropertyChanged += (_, _) => levelElement.Value = skillEntry.Level;
        skillAttributes.AddElement(levelElement, Stats.SkillLevel);

        var current = firstSkillWithRelationships;
        while (current is not null)
        {
            if (current.AttributeRelationships.Count > 0)
            {
                foreach (var relationship in current.AttributeRelationships)
                {
                    skillAttributes.AddAttributeRelationship(relationship, attackerSystem, relationship.AggregateType);
                }
            }

            current = current.MasterDefinition?.ReplacedSkill;
        }

        return skillAttributes;
    }

    /// <summary>
    /// Gets the total effective defense rate for PvM (Player versus Monster) encounters.
    /// </summary>
    /// <param name="defender">The defender.</param>
    /// <returns>The defense rate.</returns>
    public static float GetDefenseRatePvm(this IAttackable defender)
    {
        return defender.Attributes[Stats.DefenseRatePvm] + defender.Attributes[Stats.IncreaseBlockBonus];
    }

    private static bool IsAttackSuccessfulTo(this IAttacker attacker, IAttackable defender)
    {
        var hitChance = attacker.GetHitChanceTo(defender);
        return Rand.NextRandomBool(hitChance);
    }

    private static float GetHitChanceTo(this IAttacker attacker, IAttackable defender)
    {
        float defenseRate;
        float attackRate;
        if (defender is Player && attacker is Player)
        {
            defenseRate = defender.Attributes[Stats.DefenseRatePvp];
            attackRate = attacker.Attributes[Stats.AttackRatePvp];
        }
        else
        {
            defenseRate = defender.GetDefenseRatePvm();
            attackRate = attacker.Attributes[Stats.AttackRatePvm];
        }

        if (IsBalanceV1Enabled(attacker, defender))
        {
            return (float)BalanceV1.CalculateHitChance(attackRate, defenseRate);
        }

        var hitChance = CalculateHitChance(attackRate, defenseRate);

        var isPlayerVersusMonster = attacker is Player && defender is not Player;
        if (!isPlayerVersusMonster)
        {
            return hitChance;
        }

        var attackerLevel = EarlyGameBalance.GetAttackerLevel(attacker);
        return EarlyGameBalance.AdjustHitChance(attackerLevel, hitChance);
    }

    /// <summary>
    /// Calculates a continuous monotonic hit rate bounded between 0.05 and 0.95.
    /// </summary>
    /// <param name="attackRate">The attacker's accuracy/attack rate.</param>
    /// <param name="defenseRate">The defender's evasion/defense rate.</param>
    /// <returns>Hit rate bounded in [0.05, 0.95].</returns>
    public static float CalculateHitChance(float attackRate, float defenseRate)
    {
        var safeAttack = Math.Max(1.0f, float.IsFinite(attackRate) ? attackRate : 1.0f);
        var safeDefense = Math.Max(1.0f, float.IsFinite(defenseRate) ? defenseRate : 1.0f);
        var ratio = safeAttack / (safeAttack + safeDefense);
        return Math.Clamp(ratio, 0.05f, 0.95f);
    }

    /// <summary>
    /// Calculates a continuous monotonic hit rate bounded between 0.05 and 0.95.
    /// </summary>
    /// <param name="attackRate">The attacker's accuracy/attack rate.</param>
    /// <param name="defenseRate">The defender's evasion/defense rate.</param>
    /// <returns>Hit rate bounded in [0.05, 0.95].</returns>
    public static double CalculateHitChance(double attackRate, double defenseRate) =>
        (double)CalculateHitChance((float)attackRate, (float)defenseRate);
}
