// <copyright file="SoloTidesEquipmentPrices.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

/// <summary>
/// Bounded NPC pricing for ordinary equipment. The item tier and earned enhancements matter,
/// but the shop never pays back what it charges or generates Zen by repairing and selling.
/// </summary>
internal static class SoloTidesEquipmentPrices
{
    /// <summary>Uses the same stock-item value for the displayed buy price and NPC resale envelope.</summary>
    internal static bool TryQuote(Item item, GameConfiguration configuration, bool purchase, out int zen)
    {
        zen = 0;
        if (!SoloTides.IsEnabled(configuration) || item.Definition is not
            { ItemSlot: not null, IsQuestItem: false, IsAmmunition: false, Group: < 13 }
            || item.IsStackable())
        {
            return false;
        }

        var price = GetFullPrice(item);
        zen = purchase ? price : (int)Math.Floor((price / 3) * (0.5 + (0.5 * DurabilityFraction(item))));
        return true;
    }

    /// <summary>Prices repairs above resale's marginal improvement; repair with a merchant remains cheaper.</summary>
    internal static bool TryQuoteRepair(Item item, bool npcService, GameConfiguration configuration, out int zen)
    {
        zen = 0;
        if (!TryQuote(item, configuration, true, out var buying))
        {
            return false;
        }

        var missing = 1 - DurabilityFraction(item);
        var serviceFactor = npcService ? 1.0 : 1.75;
        zen = missing > 0 ? Math.Max(1, (int)Math.Ceiling((buying / 3) * missing * serviceFactor)) : 0;
        return true;
    }

    private static int GetFullPrice(Item item)
    {
        var level = Math.Min((int)item.Level, 15);
        var options = Math.Min(item.ItemOptions.Count, 6);
        var tier = Math.Clamp(item.Definition!.DropLevel / 145.0, 0, 1);
        return 7 + (int)Math.Round(206 * Math.Pow(tier, 1.45))
               + (2 * level) + ((level * level) / 6) + (options * (3 + (int)Math.Round(9 * tier)));
    }

    private static double DurabilityFraction(Item item)
    {
        var maximum = item.GetMaximumDurabilityOfOnePiece();
        return maximum <= 0 || !double.IsFinite(item.Durability) ? 1 : Math.Clamp(item.Durability / maximum, 0, 1);
    }
}
