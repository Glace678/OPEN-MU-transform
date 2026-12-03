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
    int Rank, bool Elite, bool Boss, SoloTidesStarterBudget Stats, uint Zen, double DirectHitCeiling)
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
        var legacyHealth = monster.Attributes.FirstOrDefault(a => a.AttributeDefinition?.Id == Attributes.Stats.MaximumHealth.Id)?.Value ?? 0;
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
        var normalHp = 39 + (420 * Math.Pow(p, 1.33));
        var hp = boss ? 620 + (4450 * Math.Pow(p, 1.80))
            : elite ? normalHp * (1.65 + (0.38 * p)) : normalHp;
        var minimumAttack = (int)Math.Round(3 + (38 * Math.Pow(p, 0.89)) + (boss ? 15 : elite ? 4 : 0));
        var maximumAttack = minimumAttack + (int)Math.Round(3 + (18 * p) + (boss ? 12 : elite ? 4 : 0));
        var armor = (int)Math.Round(2 + (32 * Math.Pow(p, 1.24)) + (boss ? 6 : elite ? 3 : 0));
        var evasion = (int)Math.Round(3 + (56 * Math.Pow(p, 0.94)) + (boss ? 14 : elite ? 5 : 0));
        var accuracy = (int)Math.Round(14 + (138 * Math.Pow(p, 0.87)) + (boss ? 25 : elite ? 12 : 0));
        var zen = (uint)Math.Round(5 + (23 * Math.Pow(p, 1.27)) + (boss ? 38 : elite ? 9 : 0));
        var hitCeiling = 22 + (155 * Math.Pow(p, 1.28)) + (boss ? 12 : elite ? 6 : 0);
        return new SoloTidesWorldBudget(rank, elite, boss,
            new SoloTidesStarterBudget((int)Math.Min(legacyHealth, Math.Round(hp)), minimumAttack,
                maximumAttack, armor, evasion, accuracy), zen, hitCeiling);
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

        var floor = Math.Clamp(maximumHealth * (boss ? 0.015 : elite ? 0.008 : 0.003), 1, boss ? 24 : 10);
        var bound = Math.Clamp(maximumHealth * (boss ? 0.083 : elite ? 0.055 : 0.043), boss ? 26 : 10, boss ? 96 : elite ? 44 : 30);
        return Math.Clamp(damage, (int)Math.Round(floor), (int)Math.Round(bound));
    }

    /// <summary>Reads the combat stats only; level and all non-combat fields are unchanged.</summary>
    internal bool TryGetAttribute(AttributeDefinition attribute, out float value) =>
        this.Stats.TryGetAttribute(attribute, out value);
}
