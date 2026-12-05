// <copyright file="SoloTidesEventBudget.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Low magnitude non-objective PvE mobs in event waves and stock invasions.</summary>
internal readonly record struct SoloTidesEventBudget(SoloTidesStarterBudget Stats, bool Heavy, double DamageCeiling)
{
    // Specific stock capital enemies retain the heavy role at levels below the high-wave band.
    private static readonly HashSet<short> HeavyMonsters =
    [
        38, 43, 44, 77, 78, 275, 295, 412, 440, 459, 481, 483, 485, 488, 491, 504, 505, 507, 509, 510, 511,
    ];

    /// <summary>Leaves all scripted counts, gates, traps, wave IDs, objective HP and reward IDs untouched.</summary>
    internal static SoloTidesEventBudget? Find(MonsterSpawnArea spawn, MonsterDefinition monster, bool manuallyCreatedByEvent = false)
    {
        var usesEventBudget = spawn.SpawnTrigger is SpawnTrigger.OnceAtEventStart or SpawnTrigger.AutomaticDuringEvent
            or SpawnTrigger.OnceAtWaveStart or SpawnTrigger.AutomaticDuringWave
            || (spawn.SpawnTrigger == SpawnTrigger.ManuallyForEvent && manuallyCreatedByEvent);
        if (spawn.Quantity <= 0 || spawn.MaximumHealthOverride.HasValue || monster.ObjectKind != NpcObjectKind.Monster
            || !usesEventBudget)
        {
            return null;
        }

        float Stat(AttributeDefinition definition) =>
            monster.Attributes.FirstOrDefault(a => a.AttributeDefinition?.Id == definition.Id)?.Value ?? 0;
        var level = Stat(Attributes.Stats.Level);
        var originalHealth = Stat(Attributes.Stats.MaximumHealth);
        if (!(level > 0) || !float.IsFinite(level) || originalHealth < 1 || !float.IsFinite(originalHealth))
        {
            return null;
        }

        var p = Math.Clamp(level / 150.0, 0, 1);
        var heavy = HeavyMonsters.Contains(monster.Number) || level >= 124;
        var healthCeiling = heavy ? 500 + (4000 * Math.Pow(p, 1.30)) : 64 + (630 * Math.Pow(p, 1.22));
        var health = (int)Math.Round(Math.Clamp(originalHealth * (heavy ? 0.66 : 0.59), 1, Math.Min(healthCeiling,
            Math.Max(1, originalHealth))));
        var minDamage = BoundStat(Stat(Attributes.Stats.MinimumPhysBaseDmg), 7 + (p * 35) + (heavy ? 12 : 0));
        var maxDamage = BoundStat(Stat(Attributes.Stats.MaximumPhysBaseDmg), 14 + (p * 49) + (heavy ? 20 : 0));
        var armor = BoundStat(Stat(Attributes.Stats.DefenseBase), 8 + (p * 33) + (heavy ? 8 : 0));
        var evasion = BoundStat(Stat(Attributes.Stats.DefenseRatePvm), 12 + (p * 72) + (heavy ? 10 : 0));
        var accuracy = BoundStat(Stat(Attributes.Stats.AttackRatePvm), 20 + (p * 156) + (heavy ? 17 : 0));
        var stats = new SoloTidesStarterBudget(health, Math.Min(minDamage, maxDamage), maxDamage, armor, evasion, accuracy);
        return new SoloTidesEventBudget(stats, heavy, 28 + (p * 132) + (heavy ? 20 : 0));
    }

    /// <summary>Reads only the bounded combat fields; legacy level still selects tasks and drops.</summary>
    internal bool TryGetAttribute(AttributeDefinition attribute, out float value) => this.Stats.TryGetAttribute(attribute, out value);

    private static int BoundStat(float original, double ceiling) =>
        float.IsFinite(original) && original > 0 ? (int)Math.Round(Math.Min(original, ceiling)) : 0;
}
