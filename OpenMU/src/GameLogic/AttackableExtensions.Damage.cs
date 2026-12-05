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

public static partial class AttackableExtensions
{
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
    public static async ValueTask<HitInfo> CalculateDamageAsync(this IAttacker attacker, IAttackable defender, SkillEntry? skill, bool isCombo, double damageFactor = 1.0)
    {
        if (!attacker.IsAttackSuccessfulTo(defender))
        {
            return new HitInfo(0, 0, DamageAttributes.Undefined);
        }

        Player? attackerPlayer = attacker is AttackerSurrogate surrogate ? surrogate.Owner : (attacker is Player player ? player : null);
        var balanceV1Enabled = IsBalanceV1Enabled(attacker, defender);
        bool isPvp = attackerPlayer is not null && defender is Player;
        bool isClassicPvp = isPvp && defender.Attributes[Stats.MaximumShield] == 0;
        bool isClassicPvpDuel = isClassicPvp && attackerPlayer!.DuelRoom?.Opponent == defender;
        var duelDmgDec = isClassicPvpDuel ? 0.6 : 1;

        DamageAttributes attributes = DamageAttributes.Undefined;
        bool isCriticalHit = Rand.NextRandomBool(attacker.Attributes[Stats.CriticalDamageChance]);
        bool isExcellentHit = Rand.NextRandomBool(attacker.Attributes[Stats.ExcellentDamageChance]);
        bool isIgnoringDefense = Rand.NextRandomBool(attacker.Attributes[Stats.DefenseIgnoreChance]);

        var defense = 0;
        var balanceDamageMultiplier = 1.0;
        if (isIgnoringDefense)
        {
            attributes |= DamageAttributes.IgnoreDefense;
        }
        else
        {
            var defenseAttribute = defender.GetDefenseAttribute(attacker);
            defense = (int)((defender.Attributes[defenseAttribute] + defender.Attributes[Stats.GreaterDefenseBonus]) * defender.Attributes[Stats.DefenseDecrement]);
            if (defense < 0)
            {
                defense = 0;
            }

            var attackerRank = GetBalanceCombatRank(attacker);
            double reduction = balanceV1Enabled
                ? BalanceV1.CalculateDamageReduction(defense, attackerRank)
                : CalculateArmorMitigation(defense, attackerRank);
            balanceDamageMultiplier = 1.0 - reduction;
            defense = 0;
        }

        attacker.GetBaseDmg(skill, out int baseMinDamage, out int baseMaxDamage, out DamageType damageType);
        int dmg;
        if (damageType == DamageType.Physical)
        {
            if (isExcellentHit)
            {
                dmg = (int)((baseMaxDamage * 1.2) + attacker.Attributes[Stats.ExcellentDamageBonus]);
                dmg += (int)(attacker.Attributes[Stats.CriticalDamageBonus] + attacker.Attributes[Stats.BerserkerMaxPhysDmgBonus]);
                attributes |= DamageAttributes.Excellent;
            }
            else if (isCriticalHit)
            {
                dmg = baseMaxDamage + (int)(attacker.Attributes[Stats.CriticalDamageBonus] + attacker.Attributes[Stats.BerserkerMaxPhysDmgBonus]);
                attributes |= DamageAttributes.Critical;
            }
            else
            {
                baseMinDamage += (int)attacker.Attributes[Stats.BerserkerMinPhysDmgBonus];
                baseMaxDamage += (int)attacker.Attributes[Stats.BerserkerMaxPhysDmgBonus];

                if (baseMaxDamage <= baseMinDamage)
                {
                    dmg = baseMinDamage;
                }
                else
                {
                    dmg = Rand.NextInt(baseMinDamage, baseMaxDamage);
                }
            }

            if (attacker.Attributes[Stats.HasDoubleWield] > 0)
            {
                // Double wield => 110% dmg. The attribute system already scaled the base
                // damage down to 55% (see AddDoubleWieldAttributeRelationships, which
                // multiplies PhysicalBaseDmgIncrease by 0.55), so doubling here restores
                // 110%. Do not "fix" this to a 1.1 factor without raising that 0.55 first.
                dmg += dmg;
            }

            dmg = (int)(dmg * duelDmgDec * balanceDamageMultiplier);
            dmg += GetMasterSkillTreePhysicalPassiveDamageBonus(attacker, true);

            if (attacker.Attributes[Stats.IsTwoHandedWeaponEquipped] > 0)
            {
                dmg += (int)(dmg * attacker.Attributes[Stats.TwoHandedWeaponDamageIncrease]);
            }

            if (attacker is AttackerSurrogate)
            {
                dmg += (int)attacker.Attributes[Stats.RavenBonusDamage];

                if ((attributes & (DamageAttributes.Excellent | DamageAttributes.Critical)) == DamageAttributes.Undefined)
                {
                    dmg = (int)(dmg / 1.5);
                }
            }
        }
        else
        {
            // Wizardry, Curse, and Fenrir.
            if (isExcellentHit)
            {
                dmg = (int)(baseMaxDamage * duelDmgDec * balanceDamageMultiplier);
                dmg = (int)((dmg * 1.2) + attacker.Attributes[Stats.ExcellentDamageBonus]);
                attributes |= DamageAttributes.Excellent;
            }
            else if (isCriticalHit)
            {
                dmg = (int)(baseMaxDamage * duelDmgDec * balanceDamageMultiplier);
                dmg += (int)attacker.Attributes[Stats.CriticalDamageBonus];
                attributes |= DamageAttributes.Critical;
            }
            else
            {
                if (baseMaxDamage <= baseMinDamage)
                {
                    dmg = baseMinDamage;
                }
                else
                {
                    dmg = Rand.NextInt(baseMinDamage, baseMaxDamage);
                }

                dmg = (int)(dmg * duelDmgDec * balanceDamageMultiplier);
            }
        }

        dmg += (int)attacker.Attributes[Stats.GreaterDamageBonus];

        /*Scroll of Wrath/Wizardry and Remedy of Love go here (but for now they don't exist)*/

        if (damageType == DamageType.Wizardry || damageType == DamageType.Curse)
        {
            dmg += (int)(dmg * attacker.Attributes[Stats.BerserkerProficiencyMultiplier]);
        }
        else if (damageType == DamageType.Physical)
        {
            dmg -= (int)(dmg * attacker.Attributes[Stats.WeaknessPhysDmgDecrement]);
            dmg += GetMasterSkillTreePhysicalPassiveDamageBonus(attacker, false);
        }
        else
        {
            // nothing to do
        }

        /*Scroll of Battle (crit dmg)/Strengthener (exc dmg) go here (but for now they don't exist)*/

        if (!balanceV1Enabled && !isPvp && defender.Overrates(attacker))
        {
            var overrateMultiplier = EarlyGameBalance.GetOverrateMultiplier(
                EarlyGameBalance.GetAttackerLevel(attacker));
            dmg = (int)(dmg * overrateMultiplier);
        }

        dmg -= (int)(dmg * defender.Attributes[Stats.ArmorDamageDecrease]);

        var attackerLevel = attacker is Player ? attacker.Attributes[Stats.TotalLevel] :
            attacker is AttackerSurrogate ? attackerPlayer!.Attributes![Stats.Level] : attacker.Attributes[Stats.Level];
        // Early-game minimum-damage guarantee. The legacy floor (max(1, level/10) = 1 at level 1)
        // let an attacker whose computed damage collapsed to ~0 -- e.g. a fresh character whose
        // stat->damage attribute relationships are missing after a profile marker migration mismatch
        // -- tick a newbie mob for exactly 1 damage (the "can't kill" report). Raise only the low
        // end to 4 (max(4, level/10)) so level 1 gets a real safety net while the late-game floor stays
        // identical to the legacy level/10 ramp (40 at level 400), preserving tuned late-game TTK.
        var minLevelDmg = Math.Max(1, (int)Math.Max(4.0, attackerLevel / 10.0));
        if (dmg < minLevelDmg)
        {
            dmg = minLevelDmg;
        }

        dmg = (int)(dmg * attacker.Attributes[Stats.AttackDamageIncrease]);
        if (dmg > 1)
        {
            dmg = (int)(dmg * defender.Attributes[Stats.DamageReceiveDecrement]);
        }

        if (skill != null)
        {
            var multiplier = attacker.Attributes[Stats.SkillMultiplier];

            if (skill.EnsureSkillAttributes(attacker.Attributes) is { } skillAttributes)
            {
                dmg += (int)skillAttributes[Stats.SkillFinalDamageBonus];

                var skillMultiplier = skillAttributes[Stats.SkillFinalMultiplier];
                if (skillMultiplier > 0)
                {
                    multiplier = skillMultiplier;

                    // DragonSlasher.
                    if (skill.Skill!.Number == 265 && !isPvp)
                    {
                        multiplier *= 3;
                    }
                }
            }

            dmg = (int)(dmg * multiplier * damageFactor);
        }
        else if (attacker.Attributes[Stats.IsDinorantEquipped] > 0)
        {
            dmg = (int)(dmg * 1.3);
        }
        else
        {
            // Nothing to do
        }

        float manaToll = 0;
        var soulBarrierManaToll = defender.Attributes[Stats.SoulBarrierManaTollPerHit];
        if (soulBarrierManaToll > 0 && defender.Attributes[Stats.CurrentMana] > soulBarrierManaToll)
        {
            manaToll = soulBarrierManaToll;
            float soulBarrierReduction = defender.Attributes[Stats.SoulBarrierReceiveDecrement];
            soulBarrierReduction = Math.Clamp(soulBarrierReduction, 0f, 0.9f);
            dmg -= (int)(dmg * soulBarrierReduction);
        }

        dmg += (int)attacker.Attributes[Stats.FinalDamageBonus];

        if (isPvp && attacker is not AttackerSurrogate)
        {
            dmg += (int)attacker.Attributes[Stats.FinalDamageIncreasePvp];
            dmg += GetMasterSkillTreeMasteryPvpDamageBonus(attacker);

            if (attackerPlayer!.CurrentMiniGame?.Definition.Type == MiniGameType.ChaosCastle)
            {
                // In Chaos Castle PvP damage is halved (except for raven)
                dmg /= 2;
            }
        }

        if (dmg > 0)
        {
            // To-do: Ice arrow magic effect duration is reduced by 1s for every successful hit (dmg >0)
            //        Sleep magic effect is canceled for successful hit (dmg > 0)
            if (isCombo)
            {
                dmg += (int)attacker.Attributes[Stats.ComboBonus];
                attributes |= DamageAttributes.Combo;
            }

            bool isDoubleDamage = Rand.NextRandomBool(attacker.Attributes[Stats.DoubleDamageChance]);
            if (isDoubleDamage)
            {
                dmg *= 2;
                attributes |= DamageAttributes.Double;
            }

            if (isClassicPvp && attackerPlayer!.CurrentMiniGame?.Definition.Type == MiniGameType.ChaosCastle)
            {
                // Further halve damage in Chaos Castle for classic PvP
                dmg /= 2;
            }
        }

        if (isPvp && SoloTides.IsEnabled(attackerPlayer!.GameContext.Configuration))
        {
            dmg = SoloTidesWorldBudget.CompactPlayerVersusPlayerHit(dmg,
                defender.Attributes[Stats.MaximumHealth], defender.Attributes[Stats.MaximumShield]);
        }
        else if (defender is Player && attacker is Monster worldAttacker)
        {
            if (worldAttacker.WorldBudget is { } budget)
            {
                dmg = SoloTidesWorldBudget.CompactIncomingHit(dmg, defender.Attributes[Stats.MaximumHealth], budget.Elite, budget.Boss);
            }
            else if (worldAttacker.FinaleBudget is { IsFinalBoss: true })
            {
                dmg = SoloTidesWorldBudget.CompactIncomingHit(dmg, defender.Attributes[Stats.MaximumHealth], false, true);
            }
            else if (worldAttacker.EventBudget is { } eventBudget)
            {
                dmg = SoloTidesWorldBudget.CompactIncomingHit(dmg, defender.Attributes[Stats.MaximumHealth], !eventBudget.Heavy, eventBudget.Heavy);
            }
        }
        else if ((attackerPlayer is not null || attacker is Monster { SummonedBy: not null }) && defender is Monster tideTarget)
        {
            if (tideTarget.StarterBudget is not null)
            {
                dmg = skill is null && !isCombo && attacker is Player
                    ? SoloTidesStarterBudget.CompactBasicHit(dmg, attacker.Attributes[Stats.Level])
                    : SoloTidesWorldBudget.CompactHit(dmg, 13 + (0.82 * Math.Clamp(attacker.Attributes[Stats.Level], 1, 40)));
            }
            else if (tideTarget.WorldBudget.HasValue || tideTarget.FinaleBudget is { IsFinalBoss: true })
            {
                dmg = SoloTidesWorldBudget.CampaignHit(dmg, attackerPlayer?.Level ?? attacker.Attributes[Stats.Level], SoloTidesWorldBudget.ActionCadence(attackerPlayer));
            }
            else if (tideTarget.EventBudget is { } eventBudget)
            {
                dmg = SoloTidesWorldBudget.CompactHit(dmg, eventBudget.DamageCeiling);
            }
        }

        // Clamp before the unsigned cast. A negative result (e.g. heavy reduction
        // or combo adjustment) would otherwise wrap unchecked into a huge uint and
        // apply massive damage; mana toll must not be negative either.
        dmg = Math.Max(0, dmg);
        manaToll = Math.Max(0, manaToll);
        return defender.GetHitInfo((uint)dmg, attributes, attacker, (uint)manaToll);
    }

    /// <summary>Neutral-target, noncritical base ranges for the campaign sheet. A monster's armor,
    /// skill multiplier and random hit modifiers are deliberately not claimed as a universal per-hit result.</summary>
    public static (int PhysMin, int PhysMax, int MagicMin, int MagicMax, int CurseMin, int CurseMax) GetSoloTidesPanelRanges(this Player player)
    {
        var a = player.Attributes!;
        int Scale(double raw) => SoloTidesWorldBudget.CampaignHit((int)Math.Clamp(raw, 0, int.MaxValue),
            player.Level, SoloTidesWorldBudget.ActionCadence(player));
        var all = a[Stats.AttackDamageIncrease];
        var phys = all * (a[Stats.HasDoubleWield] > 0 ? 2.0 : 1.0);
        var magic = all * a[Stats.WizardryAttackDamageIncrease];
        var curse = all * a[Stats.CurseAttackDamageIncrease];
        return (Scale(a[Stats.MinimumPhysBaseDmg] * phys), Scale(a[Stats.MaximumPhysBaseDmg] * phys),
                Scale(a[Stats.MinimumWizBaseDmg] * magic), Scale(a[Stats.MaximumWizBaseDmg] * magic),
                Scale(a[Stats.MinimumCurseBaseDmg] * curse), Scale(a[Stats.MaximumCurseBaseDmg] * curse));
    }

    /// <summary>
    /// Gets the hit information, calculates which part of the damage damages the shield and which the health.
    /// </summary>
    /// <param name="defender">The defender.</param>
    /// <param name="damage">The damage.</param>
    /// <param name="attributes">The attributes.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="manaToll">The mana reduction amount that is traded for damage (e.g. from Soul Barrier).</param>
    /// <returns>The calculated hit info.</returns>
    public static HitInfo GetHitInfo(this IAttackable defender, uint damage, DamageAttributes attributes, IAttacker attacker, uint manaToll = 0)
    {
        var shieldBypass = Rand.NextRandomBool(attacker.Attributes[Stats.ShieldBypassChance]);
        if (shieldBypass || defender.Attributes[Stats.CurrentShield] < 1)
        {
            return new HitInfo(damage, 0, attributes, manaToll);
        }

        var shieldRatio = 0.90;
        shieldRatio -= attacker.Attributes[Stats.ShieldDecreaseRateIncrease];
        shieldRatio += defender.Attributes[Stats.ShieldRateIncrease];
        shieldRatio = Math.Max(0, shieldRatio);
        shieldRatio = Math.Min(1, shieldRatio);
        return new HitInfo((uint)(damage * (1 - shieldRatio)), (uint)(damage * shieldRatio), attributes, manaToll);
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
}
