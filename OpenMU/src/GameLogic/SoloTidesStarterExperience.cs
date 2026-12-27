// <copyright file="SoloTidesStarterExperience.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;

/// <summary>
/// Plans the XP for ordinary starter kills while keeping the existing cumulative user XP table.
/// The combat budget and the enrollment profile are checked by the monster instance.
/// </summary>
internal static class SoloTidesStarterExperience
{
    // The starting campaign is calibrated against the ordinary Solo path's eightfold server rate.
    // Explicit server, map, attribute and progression choices still pass through the old reward path.
    private const double BaselineGameRate = 8;

    /// <summary>Computes a profile-specific normal base. Returns false for all unmodified encounters.</summary>
    internal static bool TryGetBaseReward(IAttackable killed, double killerLevel, IGameContext game, out double baseReward)
    {
        baseReward = 0;
        if (killed is not Monster monster || killed.IsSummonedMonster)
        {
            return false;
        }

        if (monster.WorldBudget is { } world)
        {
            baseReward = GetWorldReward(game.ExperienceTable, killerLevel, world.Rank, world.Elite, world.Boss) / BaselineGameRate;
            return true;
        }

        if (monster.StarterBudget is null)
        {
            return false;
        }

        var level = killed.Attributes[Stats.Level];
        if (!float.IsFinite(level) || level < 1 || level > 48)
        {
            return false;
        }

        baseReward = GetNominalReward(game.ExperienceTable, killerLevel, (int)level) / BaselineGameRate;
        return true;
    }

    /// <summary>Returns a deterministic nominal reward from the current progression table, before bonuses.</summary>
    internal static double GetNominalReward(long[] thresholds, double killerLevel, int targetLevel)
    {
        if (thresholds.Length < 3 || !double.IsFinite(killerLevel) || killerLevel < 1 || targetLevel is < 1 or > 48)
        {
            return 0;
        }

        // Using the current level step instead of rewriting cumulative XP protects existing saves.
        // Cap the reference step at the content level + 7, then further reduce outleveled kills.
        var referenceLevel = (int)Math.Min(Math.Min(killerLevel, targetLevel + 7), thresholds.Length - 2);
        var step = (double)thresholds[referenceLevel + 1] - thresholds[referenceLevel];
        if (!double.IsFinite(step) || step <= 0)
        {
            return 0;
        }

        var relative = killerLevel - targetLevel;
        var nominalKills = 8 + (7 * Math.Pow(Math.Clamp((referenceLevel - 1d) / 47, 0, 1), 1.4));
        var overLevel = Math.Max(0, relative - 3);
        var muchHarder = Math.Max(0, -relative - 8);
        var levelMatch = (1 - (0.06 * Math.Clamp(relative, -6, 3)))
            / ((1 + (0.22 * overLevel) + (0.008 * overLevel * overLevel)) * (1 + (0.10 * muchHarder)));
        return Math.Max(1, Math.Min(20000, step * levelMatch / nominalKills));
    }


    /// <summary>Gets ordinary campaign XP using the existing table and progressive level bands.</summary>
    internal static double GetWorldReward(long[] thresholds, double killerLevel, int rank, bool elite, bool boss)
    {
        if (thresholds.Length < 3 || !double.IsFinite(killerLevel) || killerLevel < 1 || rank is < 1 or > 252)
        {
            return 0;
        }

        // Ordinary neighboring mid/late camps should remain a choice, not a trap if the
        // player misses the one ideal warp. The gentle shoulder grows with content rank;
        // very old camps still lose relevance and no on-rank or beginner reward grows.
        var maturity = Math.Clamp((rank - 60d) / 55d, 0, 1);
        var reference = (int)Math.Min(Math.Min(killerLevel, rank + 14 + (6 * maturity)), thresholds.Length - 2);
        var step = (double)thresholds[reference + 1] - thresholds[reference];
        if (step <= 0)
        {
            return 0;
        }

        var extra = Math.Max(0, killerLevel - rank - 8);
        var underLevel = Math.Max(0, rank - killerLevel - 12);
        var cadence = 10 + (4 * Math.Pow(rank / 252.0, 1.25));
        var shoulder = Math.Min(extra, 20 * maturity);
        var beyond = extra - shoulder;
        var distance = (1 + (0.044 * shoulder) + (0.0015 * shoulder * shoulder) + (0.14 * beyond) + (0.006 * beyond * beyond))
            * (1 + (0.028 * underLevel));
        double tierMultiplier;
        if (boss)
        {
            tierMultiplier = 4.2;
        }
        else if (elite)
        {
            tierMultiplier = 1.8;
        }
        else
        {
            tierMultiplier = 1.0;
        }

        var reward = step * tierMultiplier / (cadence * distance);
        return Math.Clamp(reward, 1, 4_000_000);
    }

    /// <summary>Reads the optional master award only on vetted campaign encounters.</summary>
    internal static bool TryGetMasterReward(IAttackable killed, double masterLevel, IGameContext game, out double baseReward)
    {
        baseReward = 0;
        if (killed is not Monster monster || killed.IsSummonedMonster
            || monster.Attributes[Stats.Level] < game.Configuration.MinimumMonsterLevelForMasterExperience
            || (monster.WorldBudget is null && monster.EventBudget is null && monster.FinaleBudget is not { IsFinalBoss: true }))
        {
            return false;
        }

        var rank = monster.WorldBudget?.Rank ?? (int)Math.Clamp(monster.Attributes[Stats.Level] * 1.64, 1, 252);
        var boss = monster.WorldBudget?.Boss ?? (monster.EventBudget?.Heavy ?? (monster.FinaleBudget is { IsFinalBoss: true }));
        baseReward = GetNominalMasterReward(game.MasterExperienceTable, masterLevel, rank, boss) / 5;
        return true;
    }

    /// <summary>Gets progress toward the next real master level without rewriting old saves.</summary>
    internal static double GetNominalMasterReward(long[] thresholds, double masterLevel, int rank, bool boss)
    {
        if (thresholds.Length < 2 || !double.IsFinite(masterLevel) || masterLevel < 0 || rank is < 1 or > 252)
        {
            return 0;
        }

        var level = (int)Math.Min(masterLevel, thresholds.Length - 2);
        var step = (double)thresholds[level + 1] - thresholds[level];
        if (!(step > 0))
        {
            return 0;
        }

        var progress = level / (double)(thresholds.Length - 1);
        var cadence = 36 + (22 * Math.Sqrt(progress));
        var quality = 0.60 + (0.40 * rank / 252.0);
        return Math.Clamp((step * quality * (boss ? 2.6 : 1.0)) / cadence, 1, 4_500_000);
    }

    /// <summary>Scales one total campaign reward for eligible group members, not one reward per player.</summary>
    internal static double GetPartyPoolMultiplier(int recipients, double tide)
    {
        var extra = Math.Clamp(recipients, 1, 5) - 1;
        var finiteTide = double.IsFinite(tide) ? Math.Clamp(tide, 0, 1) : 0;
        return (1 + (0.37 * extra)) * (1 + (0.10 * finiteTide * extra / 4));
    }
}
