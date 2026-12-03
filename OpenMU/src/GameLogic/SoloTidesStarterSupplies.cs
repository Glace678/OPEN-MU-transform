// <copyright file="SoloTidesStarterSupplies.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

/// <summary>
/// Zen prices for the readily available opening supplies, independent of legacy
/// crafting valuations and without a minimum resale payout per stack fragment.
/// </summary>
internal static class SoloTidesStarterSupplies
{
    /// <summary>Refreshes combat ammunition after changing the quantity of an already equipped quiver.</summary>
    internal static void SyncQuiver(Player player, Item item)
    {
        if (item.Definition is { IsAmmunition: true } && SoloTides.IsEnabled(player.GameContext.Configuration)
            && player.Attributes is { } attributes && ReferenceEquals(player.Inventory?.EquippedAmmunitionItem, item))
        {
            attributes[Attributes.Stats.AmmunitionAmount] = (float)Math.Clamp(item.Durability, 0, byte.MaxValue);
        }
    }

    /// <summary>Attempts to quote the whole quantity of an existing opening supply item.</summary>
    /// <param name="item">The actual shop stock or inventory stack.</param>
    /// <param name="configuration">The active game configuration.</param>
    /// <param name="isPurchase">Whether quoting the buy price rather than resale.</param>
    /// <param name="price">The final amount in Zen, without a second solo divisor.</param>
    /// <returns><c>true</c> if the opening price policy covers the item.</returns>
    internal static bool TryQuote(Item item, GameConfiguration configuration, bool isPurchase, out int price)
    {
        price = 0;
        if (!SoloTides.IsEnabled(configuration) || item.Definition is not { } definition)
        {
            return false;
        }

        var units = double.IsFinite(item.Durability) ? (int)Math.Clamp(Math.Floor(item.Durability), 0, 255) : 0;
        if (definition is { Group: 4, Number: 7 or 15 })
        {
            // Ammunition is stocked as a stack; no fixed payout for a few arrows.
            price = isPurchase ? Math.Max(1, (units + 49) / 50) : units / 150;
            return true;
        }

        if (definition.Group != 14)
        {
            return false;
        }

        var unitPrice = definition.Number switch
        {
            0 => 1,       // Apple
            1 or 4 => 2,  // Small HP / mana potion
            2 or 5 => 3,  // Medium
            3 or 6 => 5,  // Large
            8 => 2,       // Antidote
            35 => 3,      // Shield recovery
            36 => 5,
            37 => 8,
            38 => 4,      // Combined recovery
            39 => 7,
            40 => 10,
            _ => 0,
        };
        if (unitPrice == 0)
        {
            return false;
        }

        var fullPrice = units * (unitPrice + (item.Level > 0 ? 1 : 0));
        price = isPurchase ? Math.Max(1, fullPrice) : fullPrice / 3;
        return true;
    }
}
