// <copyright file="SoloTidesStarterBudget.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>
/// Absolute per-spawn combat budgets for the three home maps. Monster level, loot eligibility,
/// AI, and shared definitions are deliberately independent of these combat budgets.
/// </summary>
internal readonly record struct SoloTidesStarterBudget(
    int Health,
    int MinimumAttack,
    int MaximumAttack,
    int Armor,
    int Evasion,
    int Accuracy)
{
    /// <summary>Gets the guaranteed, fixed Zen pool for this kill before party allocation.</summary>
    internal uint Zen => (uint)Math.Min(8, 3 + (Math.Max(0, this.Health - 32) / 30));

    /// <summary>Looks up an explicitly authored ordinary encounter, not an event or a shared definition alone.</summary>
    /// <param name="map">The map instance's definition.</param>
    /// <param name="spawn">The spawn definition.</param>
    /// <param name="monster">The monster definition.</param>
    /// <returns>The matching budget if this is an ordinary home-map spawn.</returns>
    internal static SoloTidesStarterBudget? Find(GameMapDefinition map, MonsterSpawnArea spawn, MonsterDefinition monster)
    {
        if (map.Discriminator != 0 || spawn.SpawnTrigger != SpawnTrigger.Automatic
            || spawn.MaximumHealthOverride.HasValue || monster.ObjectKind != NpcObjectKind.Monster)
        {
            return null;
        }

        return (map.Number, monster.Number) switch
        {
            // Lorencia: first pasture, then the graveyard and forest edge.
            (0, 3) => new(32, 2, 4, 0, 2, 14),     // Spider
            (0, 2) => new(41, 3, 5, 1, 4, 18),     // Budge Dragon
            (0, 0) => new(54, 4, 7, 2, 5, 22),     // Bull Fighter
            (0, 1) => new(66, 4, 8, 2, 7, 26),     // Hound
            (0, 4) => new(84, 6, 10, 3, 9, 32),    // Elite Bull Fighter
            (0, 6) => new(99, 6, 12, 2, 10, 35),   // Lich
            (0, 7) => new(122, 8, 14, 5, 11, 38),  // Giant
            (0, 14) => new(132, 8, 15, 5, 13, 40), // Skeleton Warrior (not the Dungeon variant)

            // Noria: agile enemies first; more armor on the golem route.
            (3, 26) => new(36, 2, 4, 0, 2, 14),   // Goblin
            (3, 27) => new(44, 3, 6, 1, 4, 20),   // Chain Scorpion
            (3, 33) => new(64, 4, 8, 2, 6, 27),   // Elite Goblin
            (3, 28) => new(76, 5, 9, 3, 7, 30),   // Beetle Monster
            (3, 29) => new(88, 6, 11, 2, 9, 34),  // Hunter
            (3, 30) => new(100, 7, 12, 3, 9, 36), // Forest Monster
            (3, 31) => new(117, 8, 14, 4, 11, 39), // Agon
            (3, 32) => new(127, 7, 14, 6, 12, 40), // Stone Golem

            // Elveland: a clear early route and a second, more dangerous half of the map.
            (51, 418) => new(40, 2, 4, 0, 2, 15),      // Strange Rabbit
            (51, 419) => new(64, 4, 8, 1, 7, 26),      // Polluted Butterfly
            (51, 420) => new(87, 6, 11, 2, 8, 33),     // Hideous Rabbit
            (51, 421) => new(109, 7, 13, 3, 11, 39),   // Werewolf
            (51, 422) => new(135, 8, 16, 4, 13, 44),   // Cursed Lich
            (51, 423) => new(156, 10, 18, 7, 14, 49),  // Totem Golem
            (51, 424) => new(181, 11, 20, 6, 16, 53),  // Grizzly
            (51, 425) => new(210, 12, 23, 8, 18, 57),  // Captain Grizzly
            _ => null,
        };
    }

    /// <summary>Returns an instance override for one combat attribute, if there is one.</summary>
    /// <param name="attribute">The requested attribute.</param>
    /// <param name="value">The absolute combat value.</param>
    /// <returns><c>true</c> if the attribute is covered by this budget.</returns>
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

        value = 0;
        return false;
    }

    /// <summary>
    /// Compresses successful basic attack damage in the very early levels without erasing
    /// the differences between weapons or forcing skills and multi-hit attacks through a per-hit floor.
    /// </summary>
    /// <param name="damage">The damage after the existing hit, defenses and bonuses.</param>
    /// <param name="level">The player's normal level.</param>
    /// <returns>The damage after the opening damage curve.</returns>
    internal static int CompactBasicHit(int damage, float level)
    {
        // Misses are handled by the caller before this point. Preserve zero damage from absorption.
        if (damage <= 0 || !float.IsFinite(level) || level < 1 || level >= 25)
        {
            return damage;
        }

        var compact = 5 + (12d * damage / (damage + 25d));
        var handoff = Math.Clamp((level - 8d) / 17, 0, 1);
        var blend = handoff * handoff * (3 - (2 * handoff));
        return (int)Math.Round(compact + ((damage - compact) * blend), MidpointRounding.AwayFromZero);
    }
}
