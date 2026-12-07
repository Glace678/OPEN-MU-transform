// <copyright file="AttackableExtensions.DamageRolls.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Roll physical and non-physical hit damage.
// Entry: CalculateDamageAsync.
// Collaborators: Damage roll and mitigation inputs.
// Invariant: Consume the same draws and retain separate duel and armor factors.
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

/// <summary>Roll physical and non-physical hit damage.</summary>
public static partial class AttackableExtensions
{
    private static int RollPhysicalDamage(
        IAttacker attacker, BaseDamageRoll roll, DamageMitigation mitigation, ref DamageAttributes attributes)
    {
        int damage;
        var baseMinDamage = roll.Minimum;
        var baseMaxDamage = roll.Maximum;
        if (roll.IsExcellent)
        {
            damage =
                (int)((baseMaxDamage * ExcellentDamageMultiplier) + attacker.Attributes[Stats.ExcellentDamageBonus]);
            damage += (int)(attacker.Attributes[Stats.CriticalDamageBonus]
                + attacker.Attributes[Stats.BerserkerMaxPhysDmgBonus]);
            attributes |= DamageAttributes.Excellent;
        }
        else if (roll.IsCritical)
        {
            damage =
                baseMaxDamage + (int)(attacker.Attributes[Stats.CriticalDamageBonus]
                    + attacker.Attributes[Stats.BerserkerMaxPhysDmgBonus]);
            attributes |= DamageAttributes.Critical;
        }
        else
        {
            baseMinDamage += (int)attacker.Attributes[Stats.BerserkerMinPhysDmgBonus];
            baseMaxDamage += (int)attacker.Attributes[Stats.BerserkerMaxPhysDmgBonus];

            if (baseMaxDamage <= baseMinDamage)
            {
                damage = baseMinDamage;
            }
            else
            {
                damage = Rand.NextInt(baseMinDamage, baseMaxDamage);
            }
        }

        if (attacker.Attributes[Stats.HasDoubleWield] > 0)
        {
            // Double wield => 110% damage. The attribute system already scaled the base
            // damage down to 55% (see AddDoubleWieldAttributeRelationships, which
            // multiplies PhysicalBaseDmgIncrease by 0.55), so doubling here restores
            // 110%. Do not "fix" this to a 1.1 factor without raising that 0.55 first.
            damage += damage;
        }

        damage = (int)(damage * mitigation.DuelShare * mitigation.ArmorShare);
        damage += GetMasterSkillTreePhysicalPassiveDamageBonus(attacker, true);

        if (attacker.Attributes[Stats.IsTwoHandedWeaponEquipped] > 0)
        {
            damage += (int)(damage * attacker.Attributes[Stats.TwoHandedWeaponDamageIncrease]);
        }

        if (attacker is AttackerSurrogate)
        {
            damage += (int)attacker.Attributes[Stats.RavenBonusDamage];

            if ((attributes & (DamageAttributes.Excellent | DamageAttributes.Critical)) == DamageAttributes.Undefined)
            {
                damage = (int)(damage / 1.5);
            }
        }

        return damage;
    }

    private static int RollNonPhysicalDamage(
        IAttacker attacker, BaseDamageRoll roll, DamageMitigation mitigation, ref DamageAttributes attributes)
    {
        int damage;
        var baseMinDamage = roll.Minimum;
        var baseMaxDamage = roll.Maximum;

        // Wizardry, Curse, and Fenrir.
        if (roll.IsExcellent)
        {
            damage = (int)(baseMaxDamage * mitigation.DuelShare * mitigation.ArmorShare);
            damage = (int)((damage * ExcellentDamageMultiplier) + attacker.Attributes[Stats.ExcellentDamageBonus]);
            attributes |= DamageAttributes.Excellent;
        }
        else if (roll.IsCritical)
        {
            damage = (int)(baseMaxDamage * mitigation.DuelShare * mitigation.ArmorShare);
            damage += (int)attacker.Attributes[Stats.CriticalDamageBonus];
            attributes |= DamageAttributes.Critical;
        }
        else
        {
            if (baseMaxDamage <= baseMinDamage)
            {
                damage = baseMinDamage;
            }
            else
            {
                damage = Rand.NextInt(baseMinDamage, baseMaxDamage);
            }

            damage = (int)(damage * mitigation.DuelShare * mitigation.ArmorShare);
        }

        return damage;
    }
}
