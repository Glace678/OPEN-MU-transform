// <copyright file="SoloTidesFinaleBudget.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Numbers for the solo finale only; original loot level and all shared definitions are intact.</summary>
internal readonly record struct SoloTidesFinaleBudget(
    bool IsFinalBoss,
    int Health,
    int MinimumAttack,
    int MaximumAttack,
    int Armor,
    int Evasion,
    int Accuracy,
    float PoisonResistance,
    float IceResistance,
    float WaterResistance,
    float FireResistance)
{
    /// <summary>Gets a budget for the original chamber's automatic single-position spawns.</summary>
    internal static SoloTidesFinaleBudget? Find(GameMapDefinition map, MonsterSpawnArea spawn, MonsterDefinition monster)
    {
        if (map.Number != SoloTidesFinale.ChamberMapNumber || map.Discriminator != 0
            || spawn.SpawnTrigger != SpawnTrigger.Automatic || spawn.MaximumHealthOverride.HasValue || spawn.Quantity <= 0
            || monster.ObjectKind != NpcObjectKind.Monster || spawn.X1 != spawn.X2 || spawn.Y1 != spawn.Y2
            || !ReferenceEquals(spawn.MonsterDefinition, monster) || !map.MonsterSpawns.Contains(spawn))
        {
            return null;
        }

        return monster.Number switch
        {
            SoloTidesFinale.BossNumber when spawn.X1 == 145 && spawn.Y1 == 31 =>
                new(true, 245000, 100, 157, 38, 80, 242, 0.40f, 0.36f, 0.28f, 0.28f),
            457 => new(false, 320, 9, 18, 15, 32, 96, 0.14f, 0.14f, 0.10f, 0.10f),
            460 or 461 or 462 => new(false, 48, 1, 3, 1, 3, 14, 0.06f, 0.06f, 0.06f, 0.06f),
            _ => null,
        };
    }

    /// <summary>Returns the explicit combat value for a finale stat if the budget covers it.</summary>
    internal bool TryGetAttribute(AttributeDefinition attribute, out float value)
    {
        if (attribute == Stats.MaximumHealth)
        {
            value = this.Health;
            return true;
        }

        if (attribute == Stats.MinimumPhysBaseDmg)
        {
            value = this.MinimumAttack;
            return true;
        }

        if (attribute == Stats.MaximumPhysBaseDmg)
        {
            value = this.MaximumAttack;
            return true;
        }

        if (attribute == Stats.DefenseBase)
        {
            value = this.Armor;
            return true;
        }

        if (attribute == Stats.DefenseRatePvm)
        {
            value = this.Evasion;
            return true;
        }

        if (attribute == Stats.AttackRatePvm)
        {
            value = this.Accuracy;
            return true;
        }

        if (attribute == Stats.PoisonResistance)
        {
            value = this.PoisonResistance;
            return true;
        }

        if (attribute == Stats.IceResistance)
        {
            value = this.IceResistance;
            return true;
        }

        if (attribute == Stats.WaterResistance)
        {
            value = this.WaterResistance;
            return true;
        }

        if (attribute == Stats.FireResistance)
        {
            value = this.FireResistance;
            return true;
        }

        value = 0;
        return false;
    }
}
