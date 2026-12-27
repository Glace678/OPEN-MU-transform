// <copyright file="SoloTidesWorldBudget.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;

/// <summary>
/// Tunes ordinary open-world PvE by a separate combat tier, without changing monster IDs,
/// original item-drop level, quest requirements, or event life overrides.
/// </summary>
internal readonly record struct SoloTidesWorldBudget(
    int Rank, bool Elite, bool Boss, SoloTidesStarterBudget Stats, uint Zen)
{
    // This classification concerns combat encounters only. Eggs, gates, waves and
    // other scripted targets keep their explicit policies until their own tests cover them.
    private static readonly HashSet<short> BossNumbers =
    [
        38, 43, 44, 77, 78, 275, 295, 412, 440, 459, 481, 483, 485, 488, 491, 504, 505, 507, 509, 510, 511,
    ];

    private static readonly HashSet<short> EliteNumbers =
    [
        49, 50, 53, 54, 66, 67, 81, 269, 331, 332, 428, 429, 432, 549, 553, 557, 574,
    ];

    /// <summary>Looks up the budget for an automatic, non-scripted map spawn.</summary>
    internal static SoloTidesWorldBudget? Find(GameMapDefinition map, MonsterSpawnArea spawn, MonsterDefinition monster)
    {
        if (spawn.SpawnTrigger != SpawnTrigger.Automatic || spawn.MaximumHealthOverride.HasValue
            || spawn.Quantity <= 0 || monster.ObjectKind != NpcObjectKind.Monster)
        {
            return null;
        }

        var legacyLevel = monster.Attributes.FirstOrDefault(a => a.AttributeDefinition?.Id == Attributes.Stats.Level.Id)?.Value ?? 0;
        var legacyHealth = monster.Attributes.FirstOrDefault(
            a => a.AttributeDefinition?.Id == Attributes.Stats.MaximumHealth.Id)?.Value ?? 0;
        if (!float.IsFinite(legacyLevel) || legacyLevel <= 0 || !float.IsFinite(legacyHealth) || legacyHealth < 1)
        {
            return null;
        }

        // The old level has drop/quest semantics. A separate rank accounts for monsters
        // reused later in a different zone with a reviewed map-specific binding.
        var reference = BalanceV1ContentRank.ResolveRank(monster, map);
        var rank = (int)Math.Round(Math.Clamp(Math.Max(legacyLevel * 1.64, reference * 0.62), 6.0, 252.0));
        var p = rank / 252.0;
        var boss = BossNumbers.Contains(monster.Number) && legacyLevel >= 15;
        var elite = !boss && EliteNumbers.Contains(monster.Number);
        var normalHp = (39 + (420 * Math.Pow(p, 1.33))) * (1 + (53 * p * p));
        double hp;
        if (boss)
        {
            hp = (620 + (4450 * Math.Pow(p, 1.80))) * (1 + (42 * p * p));
        }
        else if (elite)
        {
            hp = normalHp * (1.65 + (0.38 * p));
        }
        else
        {
            hp = normalHp;
        }

        var minimumAttack = (int)Math.Round(3 + (185 * Math.Pow(p, 1.38)) + SelectTierValue(boss, elite, 55, 16, 0));
        var maximumAttack = minimumAttack + (int)Math.Round(3 + (65 * p) + SelectTierValue(boss, elite, 30, 12, 0));
        var armor = (int)Math.Round(2 + (32 * Math.Pow(p, 1.24)) + SelectTierValue(boss, elite, 6, 3, 0));
        var evasion = (int)Math.Round(3 + (56 * Math.Pow(p, 0.94)) + SelectTierValue(boss, elite, 14, 5, 0));
        var accuracy = (int)Math.Round(14 + (138 * Math.Pow(p, 0.87)) + SelectTierValue(boss, elite, 25, 12, 0));
        var zen = (uint)Math.Round(5 + (23 * Math.Pow(p, 1.27)) + SelectTierValue(boss, elite, 38, 9, 0));
        return new SoloTidesWorldBudget(rank, elite, boss,
            new SoloTidesStarterBudget((int)Math.Round(hp), minimumAttack,
                maximumAttack, armor, evasion, accuracy), zen);
    }

    /// <summary>Converts one already-mitigated hit to campaign display units. The factor belongs to the
    /// attacker, never the target: a starter weapon does not get stronger by entering a higher map.
    /// Gear, upgrades, crits and double hits retain their ratios through the entire ordinary range.</summary>
    internal static int CampaignHit(int damage, double attackerLevel, double archetypeCadence = 1)
    {
        if (damage <= 0 || !double.IsFinite(attackerLevel))
        {
            return damage;
        }

        var progress = Math.Clamp((attackerLevel - 1) / 239d, 0, 1);
        var scaled = damage * archetypeCadence * (1 + (32 * progress * progress));
        // Reserve the top of the 16-bit hit field for extraordinary outliers.
        const double knee = 45000;
        var display = scaled <= knee ? scaled : knee + (20535 * (1 - Math.Exp(-(scaled - knee) / 20535)));
        return (int)Math.Round(display, MidpointRounding.AwayFromZero);
    }

    /// <summary>Calibrates a basic action across different native class formulas. Gear never chooses its
    /// own coefficient. Elf/MG blend allocated base stats instead of switching at a stat threshold;
    /// temporary buffs and changing a weapon therefore never downgrade the character's bracket.</summary>
    internal static double ActionCadence(Player? player)
    {
        if (player?.SelectedCharacter?.CharacterClass is not { } profession || player.Attributes is not { } stats)
        {
            return 1;
        }

        static double Blend(double energy, double other) => Math.Clamp((energy / Math.Max(1, other) - 0.55) / 1.1, 0, 1);
        return (profession.Number / 4) switch
        {
            0 => 0.88,
            1 => 0.31,
            2 => 0.40 + (0.70 * Blend(stats[Attributes.Stats.BaseEnergy], stats[Attributes.Stats.BaseAgility])),
            3 => 0.85 - (0.38 * Blend(stats[Attributes.Stats.BaseEnergy], stats[Attributes.Stats.BaseStrength])),
            4 => 1.17,
            5 => 0.26,
            _ => 1.0,
        };
    }

    /// <summary>Returns a compact hit while keeping a positive, monotone benefit from raw player damage.</summary>
    internal static int CompactHit(int damage, double ceiling)
    {
        if (damage <= 0 || !double.IsFinite(ceiling) || ceiling < 1)
        {
            return damage;
        }

        return Math.Max(1, (int)Math.Round(damage * ceiling / (damage + ceiling), MidpointRounding.AwayFromZero));
    }

    /// <summary>Scales voluntary and enabled player combat after normal duel, armor and status rules.</summary>
    internal static int CompactPlayerVersusPlayerHit(int damage, double maximumHealth, double maximumShield)
    {
        if (!double.IsFinite(maximumHealth) || !double.IsFinite(maximumShield))
        {
            return damage;
        }

        var survivability = Math.Max(0, maximumHealth) + (0.38 * Math.Max(0, maximumShield));
        return CompactHit(damage, Math.Clamp(0.091 * survivability, 16, 155));
    }

    /// <summary>Bounds a landed enemy blow after armor and status effects; a miss or immunity stays zero.</summary>
    internal static int CompactIncomingHit(int damage, double maximumHealth, bool elite, bool boss)
    {
        if (damage <= 0 || !double.IsFinite(maximumHealth) || maximumHealth < 1)
        {
            return damage;
        }

        // Armor and effects already reduced damage. Do not replace their result with an HP floor.
        var ceilingRatio = SelectTierValue(boss, elite, 0.48, 0.35, 0.28);
        var ceiling = Math.Max(1, Math.Floor(maximumHealth * ceilingRatio));
        return (int)Math.Min(damage, ceiling);
    }

    /// <summary>Reads the combat stats only; level and all non-combat fields are unchanged.</summary>
    internal bool TryGetAttribute(AttributeDefinition attribute, out float value) =>
        this.Stats.TryGetAttribute(attribute, out value);

    private static double SelectTierValue(
        bool boss, bool elite, double bossValue, double eliteValue, double normalValue)
    {
        if (boss)
        {
            return bossValue;
        }

        if (elite)
        {
            return eliteValue;
        }

        return normalValue;
    }
}
