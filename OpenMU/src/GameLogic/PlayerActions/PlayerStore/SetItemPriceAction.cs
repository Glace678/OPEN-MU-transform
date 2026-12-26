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
        var result = await player.RunPersistenceExclusiveAsync(
            () => SetPriceLockedAsync(player, slot, price)).ConfigureAwait(false);

        await player.InvokeViewPlugInAsync<IItemPriceSetResponsePlugIn>(p => p.ItemPriceSetResponseAsync(slot, result))
            .ConfigureAwait(false);
    }

    private static async ValueTask<ItemPriceResult> SetPriceLockedAsync(Player player, byte slot, int price)
    {
        if (player.PlayerState.CurrentState != PlayerState.EnteredWorld)
        {
            return ItemPriceResult.Failed;
        }

        if (player.Level < 6)
        {
            return ItemPriceResult.CharacterLevelTooLow;
        }

        if (player.ShopStorage is not { } shopStorage)
        {
            return slot < InventoryConstants.FirstStoreItemSlotIndex
                ? ItemPriceResult.ItemSlotOutOfRange
                : ItemPriceResult.ItemNotFound;
        }

        using (await shopStorage.StoreLock.LockAsync().ConfigureAwait(false))
        {
            if (player.PlayerState.CurrentState != PlayerState.EnteredWorld || shopStorage.StoreOpen)
            {
                // Changing a price while the shop is open would race with a buyer that has already
                // read the old price (TOCTOU); the shop must be closed before prices can change.
                return ItemPriceResult.Failed;
            }

            if (slot < InventoryConstants.FirstStoreItemSlotIndex)
            {
                // Only items in the shop storage may be priced; slots below the first store slot
                // belong to the regular inventory.
                return ItemPriceResult.ItemSlotOutOfRange;
            }

            return ApplyPrice(player, shopStorage, slot, price);
        }
    }

    private static ItemPriceResult ApplyPrice(Player player, IShopStorage shopStorage, byte slot, int price)
    {
        // Look the item up in the shop storage only, instead of scanning the whole inventory.
        var item = shopStorage.GetItem(slot);
        if (item is null)
        {
            return ItemPriceResult.ItemNotFound;
        }

        var maxPrice = player.GameContext?.Configuration?.MaximumInventoryMoney ?? int.MaxValue;
        if (price < 0 || price > maxPrice)
        {
            // Validate before mutating: a negative or over-limit price must not alter the existing price.
            return ItemPriceResult.PriceNegative;
        }

        // A price of 0 clears the price and removes the item from sale.
        item.StorePrice = price > 0 ? price : null;
        return ItemPriceResult.Success;
    }
}
