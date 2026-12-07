// <copyright file="BotShoppingHandler.Quotes.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Select repair and refill offers against the current wallet.
// Entry: RepairGearAsync and purchase helpers.
// Collaborators: ItemPriceCalculator and live merchant tax quotes.
// Invariant: Choose the first affordable offer in the original order.
namespace MUnique.OpenMU.GameLogic.Bots;

using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.Pathfinding;

/// <summary>Select repair and refill offers against the current wallet.</summary>
internal static partial class BotShoppingHandler
{
    /// <summary>
    /// Repairs the equipped gear while the merchant dialog is open, which is what earns the NPC discount
    /// (see <see cref="ItemPriceCalculator.CalculateRepairPrice(Item, bool)"/>). Repairing in the field without a
    /// dialog - what the MU Helper's own auto repair does, and why it stays off for bots - pays the full
    /// price instead. The cost scales with the missing durability, so repairing on every visit costs
    /// about the same as one big repair later, and never lets an item reach zero, where the price is
    /// multiplied by the destroyed-item penalty on top.
    /// </summary>
    /// <returns>The number of items which were repaired.</returns>
    private static async ValueTask<int> RepairGearAsync(OfflinePlayer player)
    {
        if (player.Inventory is not { } inventory)
        {
            return 0;
        }

        var damaged = new List<(byte Slot, long Price)>();
        var firstSlot = InventoryConstants.FirstEquippableItemSlotIndex;
        var lastSlot = InventoryConstants.LastEquippableItemSlotIndex;
        for (var slot = firstSlot; slot <= lastSlot; slot++)
        {
            if (slot == InventoryConstants.PetSlot)
            {
                continue; // pets are repaired by the pet trainer, not here.
            }

            if (inventory.GetItem(slot) is { } item
                && item.Durability() < item.GetMaximumDurabilityOfOnePiece())
            {
                var repairPrice = PriceCalculator.CalculateNpcRepairPrice(item, true, player.GameContext.Configuration);
                damaged.Add((slot, repairPrice));
            }
        }

        // Cheapest first, and never spend down to nothing: repairing everything a bot owns can cost more
        // than it has, and `RepairAllItemsAsync` would take the money for the first pieces and stop -
        // leaving the rest at zero durability AND the bot too poor to shop again, which is a trap it
        // cannot get out of, because the merchant trip is the only place its gear ever gets repaired.
        var repaired = 0;
        foreach (var (slot, price) in damaged.OrderBy(d => d.Price))
        {
            if (player.Money - price < MinZenReserve)
            {
                continue;
            }

            await RepairAction.RepairItemAsync(player, slot).ConfigureAwait(false);
            if (inventory.GetItem(slot) is { } item
                && item.Durability() >= item.GetMaximumDurabilityOfOnePiece())
            {
                repaired++;
            }
        }

        return repaired;
    }

    /// <summary>
    /// Restocks the potions the offline AI actually drinks, buying the biggest stack the bot can afford
    /// of the best kind the merchant offers. Merchants often carry the same potion as a small and a large
    /// stack; taking the first match would buy the tiny one twenty times over.
    /// </summary>
    private static async ValueTask<int> BuyPotionsAsync(OfflinePlayer player, ItemStorage store)
    {
        var target = GetPotionStockTarget(player);
        var bought = 0;
        foreach (var priority in GetLowPotionKinds(player))
        {
            for (var i = 0; i < MaxPurchasesPerKind && GetCharges(player, priority) < target; i++)
            {
                if (await FindBestOfferAsync(player, store, priority).ConfigureAwait(false) is not { } offer)
                {
                    break; // the merchant has none of this kind, or none the bot can afford.
                }

                var moneyBefore = player.Money;
                await BuyAction.BuyItemAsync(player, offer.ItemSlot).ConfigureAwait(false);
                if (player.Money >= moneyBefore)
                {
                    break; // purchase failed (no money / no space)
                }

                bought++;
            }
        }

        return bought;
    }

    /// <summary>
    /// Buys the jewels the bot can spend on its own gear, if the merchant happens to sell any. No stock
    /// merchant does, so on a default configuration this simply never fires - it is here for servers
    /// which put jewels into their shops, where it turns a bot's Zen into actual progress instead of
    /// letting it pile up against the money limit.
    /// </summary>
    private static async ValueTask<int> BuyJewelsAsync(OfflinePlayer player, ItemStorage store)
    {
        var bought = 0;
        var stockLimit = BotJewelHandler.GetStockLimit(player);
        foreach (var identifier in BotJewelHandler.UsableJewels)
        {
            while (bought < MaxJewelPurchasesPerTrip
                   && BotJewelHandler.CountInStock(player, identifier) < stockLimit
                   && await FindAffordableOfferAsync(player, store, identifier, JewelPurchaseReserve)
                       .ConfigureAwait(false) is { } offer)
            {
                var moneyBefore = player.Money;
                await BuyAction.BuyItemAsync(player, offer.ItemSlot).ConfigureAwait(false);
                if (player.Money >= moneyBefore)
                {
                    break; // purchase failed (no money / no space)
                }

                bought++;
            }
        }

        return bought;
    }

    /// <summary>
    /// Gets the potion kinds whose stock is running low, as the priority lists the offline AI drinks by.
    /// The charges are counted over the whole list, not per item number: a bot with a full stack of
    /// medium healing potions is not out of healing just because it holds no large ones.
    /// </summary>
    private static IEnumerable<ItemIdentifier[]> GetLowPotionKinds(Player player)
    {
        var low = GetPotionStockTarget(player) * PotionLowThresholdPercent / 100;
        if (GetCharges(player, HealingHandler.HealthPotionPriority) < low)
        {
            yield return HealingHandler.HealthPotionPriority;
        }

        if (GetCharges(player, HealingHandler.ManaPotionPriority) < low)
        {
            yield return HealingHandler.ManaPotionPriority;
        }
    }

    private static int GetPotionStockTarget(Player player)
        => BotFeaturePlugIn.GetConfiguration(player.GameContext)?.GetEffectivePotionStockCharges() ?? 60;

    private static int GetCharges(Player player, ItemIdentifier[] kinds)
    {
        if (player.Inventory is not { } inventory)
        {
            return 0;
        }

        double charges = 0;
        foreach (var item in inventory.Items)
        {
            if (item.Definition is { } definition
                && kinds.Contains(new ItemIdentifier(definition.Number, definition.Group)))
            {
                charges += item.Durability;
            }
        }

        return (int)charges;
    }

    /// <summary>
    /// Finds the best offer for a potion list: the highest priority kind the merchant has and the bot can
    /// afford, and of that kind the biggest stack - one purchase of a 255 charge stack beats twenty
    /// purchases of a stack of three, in Zen spent per charge as well as in backpack slots used.
    /// </summary>
    private static async ValueTask<Item?> FindBestOfferAsync(
        Player player,
        ItemStorage store,
        ItemIdentifier[] priority)
    {
        foreach (var identifier in priority)
        {
            // No reserve for potions on purpose: they are what keeps the bot alive and hunting, so
            // spending the last coin on them is right. Holding a reserve back here meant a bot which
            // the repair had left just under it walked to the merchant and bought nothing at all.
            if (await FindAffordableOfferAsync(player, store, identifier, 0).ConfigureAwait(false) is { } offer)
            {
                return offer;
            }
        }

        return null;
    }

    private static async ValueTask<Item?> FindAffordableOfferAsync(
        Player player,
        ItemStorage store,
        ItemIdentifier identifier,
        int reserve)
    {
        // The actual purchase charges the store price including the Castle Siege tax, so the
        // affordability check has to use the same quote. Otherwise a tax which is only added at the
        // till makes a "affordable" offer fail, and the restock loop would stop even though smaller
        // stacks would still fit into the budget.
        foreach (var item in store.Items
                     .Where(i => Matches(i, identifier))
                     .OrderByDescending(i => i.Durability))
        {
            var basePrice = SoloBalance.ScalePrice(
                PriceCalculator.CalculateFinalBuyingPrice(item, player.GameContext.Configuration),
                player.GameContext.Configuration);
            var totalPrice = await TaxProvider.GetStoreTotalCostAsync(player, basePrice).ConfigureAwait(false);
            if (totalPrice is { } cost && cost + reserve <= player.Money)
            {
                return item;
            }
        }

        return null;
    }
}
