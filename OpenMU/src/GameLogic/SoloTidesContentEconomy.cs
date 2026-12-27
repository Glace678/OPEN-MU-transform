// <copyright file="SoloTidesContentEconomy.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Quests;

/// <summary>Numerical ceilings for real recipe and quest transactions after validation of ownership and stage.</summary>
internal static class SoloTidesContentEconomy
{
    /// <summary>Converts a legacy mix price once to ordinary capped Zen, preserving a true zero price.</summary>
    internal static int CraftFee(int legacyPrice)
    {
        if (legacyPrice <= 0)
        {
            return 0;
        }

        var unit = SoloBalance.ScalePrice(legacyPrice);
        return (int)Math.Min(unit, Math.Round(25 + (13 * Math.Sqrt(unit))));
    }

    /// <summary>Limits one quest's repeatable or first clear experience relative to its real level step.</summary>
    internal static int QuestExperience(QuestDefinition quest, int value, long[] thresholds)
    {
        if (value <= 0 || IsEmptyRepeat(quest) || thresholds.Length < 3)
        {
            return 0;
        }

        var reference = Math.Clamp(quest.MinimumCharacterLevel, 1, thresholds.Length - 2);
        var step = (double)thresholds[reference + 1] - thresholds[reference];
        if (!(step > 0) || !double.IsFinite(step))
        {
            return 0;
        }

        return (int)Math.Clamp(Math.Floor(Math.Min(value, step * (quest.Repeatable ? 0.85 : 2.0))), 1, value);
    }

    /// <summary>Keeps Zen rewards above zero when there was a positive real reward and an actual objective.</summary>
    internal static int QuestMoney(QuestDefinition quest, int value) =>
        value <= 0 || IsEmptyRepeat(quest)
            ? 0
            : Math.Min(value, 18 + (3 * Math.Clamp(quest.MinimumCharacterLevel, 1, 400)));

    /// <summary>Replaces the old indefinitely accumulating quest perk with a small visible one-time grant.</summary>
    internal static int QuestPerLevelPerk(QuestDefinition quest, int value) =>
        quest.Repeatable || value <= 0 ? 0 : Math.Min(value, 4) * (8 + Math.Clamp(quest.MinimumCharacterLevel, 1, 240) / 24);

    /// <summary>Regular PvE death does not charge stored savings or an entire wallet.</summary>
    internal static int DeathWalletLoss(int money, int level, bool master)
    {
        if (money <= 0 || (level <= 12 && !master))
        {
            return 0;
        }

        var p = Math.Clamp(level / 240.0, 0, 1);
        var cap = (int)Math.Round(master ? 120 : 10 + (72 * Math.Pow(p, 1.35)));
        var fraction = master ? 0.017 : 0.004 + (0.009 * p);
        return Math.Min(cap, (int)Math.Floor(money * fraction));
    }

    /// <summary>Opening levels lose no XP; later ordinary PvE deaths lose at most one percent of a level.</summary>
    internal static double DeathExperienceLossPercentage(int level, bool master)
    {
        if (master)
        {
            return 0.45;
        }

        if (level <= 12)
        {
            return 0;
        }

        return 0.45 + (0.35 * Math.Min(400, level) / 400);
    }

    private static bool IsEmptyRepeat(QuestDefinition quest)
        => quest.Repeatable && quest.RequiredStartMoney <= 0
           && !quest.RequiredItems.Any(i => i.MinimumNumber > 0)
           && !quest.RequiredMonsterKills.Any(k => k.MinimumNumber > 0);
}
