// <copyright file="AttackableExtensions.Damage.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 一次攻击的命中后结算和伤害公式。
// 入口：CalculateDamageAsync、GetHitInfo。
// 协作：共享 AttackableExtensions.cs 持有的状态和依赖。
// 随机采样次数、护甲曲线、乘加次序和截断规则不变。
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

/// <summary>Calculates hit results with the selected combat rules.</summary>
public static partial class AttackableExtensions
{
    private const double ClassicDuelDamageShare = 0.6;
    private const double ExcellentDamageMultiplier = 1.2;
    private const double DinorantDamageMultiplier = 1.3;
    private const short DragonSlasherSkillId = 265;
    private const int DragonSlasherPvmMultiplier = 3;

    /// <summary>
    /// Calculates the damage using a skill.
    /// </summary>
    /// <param name="attacker">The object that is attacking.</param>
    /// <param name="defender">The object that is defending.</param>
    /// <param name="skill">The skill that is used.</param>
    /// <param name="isCombo">If set to <c>true</c>, the damage gets increased by a combo bonus.</param>
    /// <param name="damageFactor">The damage factor.</param>
    /// <returns>
    /// The hit information.
    /// </returns>
    public static async ValueTask<HitInfo> CalculateDamageAsync(
        this IAttacker attacker,
        IAttackable defender,
        SkillEntry? skill,
        bool isCombo,
        double damageFactor = 1.0)
    {
        if (!attacker.IsAttackSuccessfulTo(defender))
        {
            return new HitInfo(0, 0, DamageAttributes.Undefined);
        }

        Player? attackerPlayer = attacker as Player;
        if (attacker is AttackerSurrogate surrogate)
        {
            attackerPlayer = surrogate.Owner;
        }

        var balanceV1Enabled = IsBalanceV1Enabled(attacker, defender);
        bool isPvp = attackerPlayer is not null && defender is Player;
        bool isClassicPvp = isPvp && defender.Attributes[Stats.MaximumShield] == 0;
        bool isClassicPvpDuel = isClassicPvp && attackerPlayer!.DuelRoom?.Opponent == defender;
        var duelDamageShare = isClassicPvpDuel ? ClassicDuelDamageShare : 1;

        DamageAttributes attributes = DamageAttributes.Undefined;
        bool isCriticalHit = Rand.NextRandomBool(attacker.Attributes[Stats.CriticalDamageChance]);
        bool isExcellentHit = Rand.NextRandomBool(attacker.Attributes[Stats.ExcellentDamageChance]);
        bool isIgnoringDefense = Rand.NextRandomBool(attacker.Attributes[Stats.DefenseIgnoreChance]);
        var armorDamageShare = 1.0;
        if (isIgnoringDefense)
        {
            attributes |= DamageAttributes.IgnoreDefense;
        }
        else
        {
            armorDamageShare = GetArmorDamageShare(attacker, defender, balanceV1Enabled);
        }

        attacker.GetBaseDmg(skill, out int minimumDamage, out int maximumDamage, out DamageType damageType);
        var baseRoll = new BaseDamageRoll(minimumDamage, maximumDamage, isCriticalHit, isExcellentHit);
        var mitigation = new DamageMitigation(duelDamageShare, armorDamageShare);
        var damage = damageType == DamageType.Physical
            ? RollPhysicalDamage(attacker, baseRoll, mitigation, ref attributes)
            : RollNonPhysicalDamage(attacker, baseRoll, mitigation, ref attributes);

        damage = ApplyCharacterDamageModifiers(attacker, damageType, damage);
        damage = ApplyDefenderDamageModifiers(attacker, defender, attackerPlayer, balanceV1Enabled, isPvp, damage);
        damage = ApplySkillDamageModifier(attacker, skill, isPvp, damageFactor, damage);
        damage = ApplySoulBarrier(defender, damage, out float manaToll);
        damage = ApplyFinalDamageBonuses(attacker, attackerPlayer, isPvp, damage);
        damage = ApplySuccessfulHitBonuses(attacker, attackerPlayer, isClassicPvp, isCombo, damage, ref attributes);
        damage = ApplySoloTidesDamageBudget(attacker, defender, attackerPlayer, skill, isPvp, isCombo, damage);

        // Clamp before the unsigned cast. A negative result (e.g. heavy reduction
        // or combo adjustment) would otherwise wrap unchecked into a huge uint and
        // apply massive damage; mana toll must not be negative either.
        damage = Math.Max(0, damage);
        manaToll = Math.Max(0, manaToll);
        return defender.GetHitInfo((uint)damage, attributes, attacker, (uint)manaToll);
    }

    /// <summary>Neutral-target, noncritical base ranges for the campaign sheet. A monster's armor,
    /// skill multiplier and random hit modifiers are deliberately not claimed as a universal per-hit result.</summary>
    /// <param name="player">The character for whom the base ranges are evaluated.</param>
    /// <returns>Neutral-target damage ranges in physical, magic, and curse order.</returns>
    public static (int PhysMin, int PhysMax, int MagicMin, int MagicMax, int CurseMin,
        int CurseMax) GetSoloTidesPanelRanges(this Player player)
    {
        var a = player.Attributes!;
        int Scale(double raw) => SoloTidesWorldBudget.CampaignHit(
            (int)Math.Clamp(raw, 0, int.MaxValue),
            player.Level,
            SoloTidesWorldBudget.ActionCadence(player));
        var all = a[Stats.AttackDamageIncrease];
        var phys = all * (a[Stats.HasDoubleWield] > 0 ? 2.0 : 1.0);
        var magic = all * a[Stats.WizardryAttackDamageIncrease];
        var curse = all * a[Stats.CurseAttackDamageIncrease];
        return (Scale(a[Stats.MinimumPhysBaseDmg] * phys), Scale(a[Stats.MaximumPhysBaseDmg] * phys),
                Scale(a[Stats.MinimumWizBaseDmg] * magic), Scale(a[Stats.MaximumWizBaseDmg] * magic),
                Scale(a[Stats.MinimumCurseBaseDmg] * curse), Scale(a[Stats.MaximumCurseBaseDmg] * curse));
    }

    /// <summary>
    /// Calculates the hyperbolic armor mitigation fraction: Armor / (Armor + 70 + 2.4 * rank).
    /// </summary>
    /// <param name="armor">The defender's effective armor/defense.</param>
    /// <param name="attackerRank">The attacker's combat rank or level.</param>
    /// <returns>Damage reduction fraction in [0, 0.70].</returns>
    public static double CalculateArmorMitigation(double armor, double attackerRank)
    {
        var safeArmor = Math.Max(0, double.IsFinite(armor) ? armor : 0);
        var safeRank = Math.Max(1, double.IsFinite(attackerRank) ? attackerRank : 1);
        var armorReduction = safeArmor / (safeArmor + 70.0 + (2.4 * safeRank));
        return Math.Clamp(armorReduction, 0.0, 0.60);
    }

    /// <summary>
    /// Calculates the damage after hyperbolic armor mitigation.
    /// </summary>
    /// <param name="baseDamage">The incoming base damage.</param>
    /// <param name="armor">The defender's effective armor/defense.</param>
    /// <param name="attackerRank">The attacker's combat rank or level.</param>
    /// <returns>Mitigated damage amount.</returns>
    public static double CalculateDamage(double baseDamage, double armor, double attackerRank)
    {
        var mitigation = CalculateArmorMitigation(armor, attackerRank);
        return Math.Max(1.0, baseDamage * (1.0 - mitigation));
    }

    private static double GetArmorDamageShare(IAttacker attacker, IAttackable defender, bool balanceV1Enabled)
    {
        var defenseAttribute = defender.GetDefenseAttribute(attacker);
        var defenseBeforeDecrement =
            defender.Attributes[defenseAttribute] + defender.Attributes[Stats.GreaterDefenseBonus];
        var defense = (int)(defenseBeforeDecrement * defender.Attributes[Stats.DefenseDecrement]);
        defense = Math.Max(0, defense);

        var attackerRank = GetBalanceCombatRank(attacker);
        double reduction = balanceV1Enabled
            ? BalanceV1.CalculateDamageReduction(defense, attackerRank)
            : CalculateArmorMitigation(defense, attackerRank);
        return 1.0 - reduction;
    }

    private static int ApplyCharacterDamageModifiers(IAttacker attacker, DamageType damageType, int damage)
    {
        damage += (int)attacker.Attributes[Stats.GreaterDamageBonus];

        if (damageType == DamageType.Wizardry || damageType == DamageType.Curse)
        {
            damage += (int)(damage * attacker.Attributes[Stats.BerserkerProficiencyMultiplier]);
        }
        else if (damageType == DamageType.Physical)
        {
            damage -= (int)(damage * attacker.Attributes[Stats.WeaknessPhysDmgDecrement]);
            damage += GetMasterSkillTreePhysicalPassiveDamageBonus(attacker, false);
        }

        return damage;
    }

    private static int ApplyDefenderDamageModifiers(
        IAttacker attacker, IAttackable defender, Player? attackerPlayer, bool balanceV1Enabled, bool isPvp, int damage)
    {
        if (!balanceV1Enabled && !isPvp && defender.Overrates(attacker))
        {
            var overrateMultiplier = EarlyGameBalance.GetOverrateMultiplier(
                EarlyGameBalance.GetAttackerLevel(attacker));
            damage = (int)(damage * overrateMultiplier);
        }

        damage -= (int)(damage * defender.Attributes[Stats.ArmorDamageDecrease]);

        var attackerLevel = GetAttackerLevel(attacker, attackerPlayer);

        // Early-game minimum-damage guarantee. The legacy floor (max(1, level/10) = 1 at level 1)
        // let an attacker whose computed damage collapsed to ~0 -- e.g. a fresh character whose
        // stat->damage attribute relationships are missing after a profile marker migration mismatch
        // -- tick a newbie mob for exactly 1 damage (the "can't kill" report). Raise only the low
        // end to 4 (max(4, level/10)) so level 1 gets a real safety net while the late-game floor stays
        // identical to the legacy level/10 ramp (40 at level 400), preserving tuned late-game TTK.
        var minLevelDmg = Math.Max(1, (int)Math.Max(4.0, attackerLevel / 10.0));
        if (damage < minLevelDmg)
        {
            damage = minLevelDmg;
        }

        damage = (int)(damage * attacker.Attributes[Stats.AttackDamageIncrease]);
        if (damage > 1)
        {
            damage = (int)(damage * defender.Attributes[Stats.DamageReceiveDecrement]);
        }

        return damage;
    }

    private static float GetAttackerLevel(IAttacker attacker, Player? attackerPlayer)
    {
        if (attacker is Player)
        {
            return attacker.Attributes[Stats.TotalLevel];
        }

        if (attacker is AttackerSurrogate)
        {
            return attackerPlayer!.Attributes![Stats.Level];
        }

        return attacker.Attributes[Stats.Level];
    }

    private static int ApplySkillDamageModifier(
        IAttacker attacker, SkillEntry? skill, bool isPvp, double damageFactor, int damage)
    {
        if (skill is null)
        {
            if (attacker.Attributes[Stats.IsDinorantEquipped] > 0)
            {
                return (int)(damage * DinorantDamageMultiplier);
            }

            return damage;
        }

        var multiplier = attacker.Attributes[Stats.SkillMultiplier];
        if (skill.EnsureSkillAttributes(attacker.Attributes) is { } skillAttributes)
        {
            damage += (int)skillAttributes[Stats.SkillFinalDamageBonus];

            var skillMultiplier = skillAttributes[Stats.SkillFinalMultiplier];
            if (skillMultiplier > 0)
            {
                multiplier = skillMultiplier;
                if (skill.Skill!.Number == DragonSlasherSkillId && !isPvp)
                {
                    multiplier *= DragonSlasherPvmMultiplier;
                }
            }
        }

        return (int)(damage * multiplier * damageFactor);
    }

    private static int ApplySoulBarrier(IAttackable defender, int damage, out float manaToll)
    {
        manaToll = 0;
        var soulBarrierManaToll = defender.Attributes[Stats.SoulBarrierManaTollPerHit];
        if (soulBarrierManaToll > 0 && defender.Attributes[Stats.CurrentMana] > soulBarrierManaToll)
        {
            manaToll = soulBarrierManaToll;
            float soulBarrierReduction = defender.Attributes[Stats.SoulBarrierReceiveDecrement];
            soulBarrierReduction = Math.Clamp(soulBarrierReduction, 0f, 0.9f);
            damage -= (int)(damage * soulBarrierReduction);
        }

        return damage;
    }

    private static int ApplyFinalDamageBonuses(IAttacker attacker, Player? attackerPlayer, bool isPvp, int damage)
    {
        damage += (int)attacker.Attributes[Stats.FinalDamageBonus];

        if (isPvp && attacker is not AttackerSurrogate)
        {
            damage += (int)attacker.Attributes[Stats.FinalDamageIncreasePvp];
            damage += GetMasterSkillTreeMasteryPvpDamageBonus(attacker);

            if (attackerPlayer!.CurrentMiniGame?.Definition.Type == MiniGameType.ChaosCastle)
            {
                // In Chaos Castle PvP damage is halved (except for raven)
                damage /= 2;
            }
        }

        return damage;
    }

    private static int ApplySuccessfulHitBonuses(
        IAttacker attacker,
        Player? attackerPlayer,
        bool isClassicPvp,
        bool isCombo,
        int damage,
        ref DamageAttributes attributes)
    {
        if (damage <= 0)
        {
            return damage;
        }

        // To-do: Ice arrow magic effect duration is reduced by 1s for every successful hit (damage >0)
        //        Sleep magic effect is canceled for successful hit (damage > 0)
        if (isCombo)
        {
            damage += (int)attacker.Attributes[Stats.ComboBonus];
            attributes |= DamageAttributes.Combo;
        }

        bool isDoubleDamage = Rand.NextRandomBool(attacker.Attributes[Stats.DoubleDamageChance]);
        if (isDoubleDamage)
        {
            damage *= 2;
            attributes |= DamageAttributes.Double;
        }

        if (isClassicPvp && attackerPlayer!.CurrentMiniGame?.Definition.Type == MiniGameType.ChaosCastle)
        {
            // Further halve damage in Chaos Castle for classic PvP
            damage /= 2;
        }

        return damage;
    }

    private static bool IsBalanceV1Enabled(IAttacker attacker, IAttackable defender)
    {
        var attackerPlayer = attacker as Player ?? (attacker as IPlayerSurrogate)?.Owner;
        var defenderPlayer = defender as Player;
        var configuration = attackerPlayer?.GameContext.Configuration ?? defenderPlayer?.GameContext.Configuration;
        return configuration is not null && BalanceV1.IsEnabled(configuration);
    }

    private static double GetBalanceCombatRank(IAttacker attacker)
    {
        if (attacker is NonPlayerCharacter and IAttackable target && !target.IsSummonedMonster)
        {
            return BalanceV1ContentRank.ResolveRank(target);
        }

        var level = attacker.Attributes[Stats.Level];
        if (level < 1)
        {
            level = attacker.Attributes[Stats.TotalLevel];
        }

        return BalanceV1.GetCombatRank(level, attacker.Attributes[Stats.MasterLevel]);
    }

    private static AttributeDefinition GetDefenseAttribute(this IAttackable defender, IAttacker attacker)
    {
        if (attacker is Player or AttackerSurrogate && defender is Player)
        {
            return Stats.DefensePvp;
        }

        return Stats.DefensePvm;
    }

    private static bool Overrates(this IAttackable defender, IAttacker attacker)
    {
        return defender.GetDefenseRatePvm() > attacker.Attributes[Stats.AttackRatePvm];
    }

    private readonly record struct BaseDamageRoll(int Minimum, int Maximum, bool IsCritical, bool IsExcellent);

    // Keep the two multipliers separate: folding them would change rounding near the integer cast.
    private readonly record struct DamageMitigation(double DuelShare, double ArmorShare);
}
