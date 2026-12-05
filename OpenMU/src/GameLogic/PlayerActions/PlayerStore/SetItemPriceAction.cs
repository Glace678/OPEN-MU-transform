// <copyright file="SetItemPriceAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;

using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.PlayerShop;

/// <summary>
/// Action to set the price of an item in the player shop.
/// </summary>
public class SetItemPriceAction
{
    /// <summary>
    /// Sets the price of an item.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="slot">The slot of the item in the store.</param>
    /// <param name="price">The price.</param>
    public async ValueTask SetPriceAsync(Player player, byte slot, int price)
    {
        ItemPriceResult result;
        if (player.Level < 6)
        {
            result = ItemPriceResult.CharacterLevelTooLow;
        }
        else if (player.ShopStorage?.StoreOpen ?? false)
        {
            // Changing a price while the shop is open would race with a buyer that has already
            // read the old price (TOCTOU); the shop must be closed before prices can change.
            result = ItemPriceResult.Failed;
        }
        else if (slot < InventoryConstants.FirstStoreItemSlotIndex)
        {
            // Only items in the shop storage may be priced; slots below the first store slot
            // belong to the regular inventory.
            result = ItemPriceResult.ItemSlotOutOfRange;
        }
        else
        {
            result = ItemPriceResult.ItemNotFound;

            // Look the item up in the shop storage only, instead of scanning the whole inventory.
            var item = player.ShopStorage?.GetItem(slot);
            if (item is { })
            {
                if (price < 0)
                {
                    // Validate before mutating: a negative price must not clear the existing price.
                    result = ItemPriceResult.PriceNegative;
                }
                else if (price > (player.GameContext?.Configuration?.MaximumInventoryMoney ?? int.MaxValue))
                {
                    // Defensive upper bound: a price above the maximum money a buyer can carry can
                    // never actually be paid (every buyer is capped at the same limit), so reject it
                    // instead of storing an absurd value that would also overflow a naive settlement.
                    result = ItemPriceResult.PriceNegative;
                }
                else
                {
                    // A price of 0 (or null) clears the price and removes the item from sale.
                    item.StorePrice = price > 0 ? price : (int?)null;
                    result = ItemPriceResult.Success;
                }
            }
        }

        await player.InvokeViewPlugInAsync<IItemPriceSetResponsePlugIn>(p => p.ItemPriceSetResponseAsync(slot, result))
            .ConfigureAwait(false);
    }
}
