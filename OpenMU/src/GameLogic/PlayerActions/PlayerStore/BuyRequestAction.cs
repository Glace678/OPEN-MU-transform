// <copyright file="BuyRequestAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;

using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;

/// <summary>
/// Action to buy an item from another player shop.
/// </summary>
public class BuyRequestAction
{
    private readonly CloseStoreAction _closeStoreAction = new();

    /// <summary>
    /// Buys the item from another player shop.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="requestedPlayer">The requested player.</param>
    /// <param name="slot">The slot.</param>
    public ValueTask BuyItemAsync(Player player, Player requestedPlayer, byte slot)
        => player.RunWithParticipantAsync(requestedPlayer, () => this.BuyLockedAsync(player, requestedPlayer, slot));

    private async ValueTask BuyLockedAsync(Player buyer, Player seller, byte slot)
    {
        using var loggerScope = buyer.Logger.BeginScope(this.GetType());
        var result = ValidateParticipants(buyer, seller, slot);
        Item? sold = null;
        if (result == ItemBuyResult.Success)
        {
            using (await seller.ShopStorage!.StoreLock.LockAsync().ConfigureAwait(false))
            {
                (result, sold) = await SettleAsync(buyer, seller, slot).ConfigureAwait(false);
            }
        }

        await buyer.InvokeViewPlugInAsync<IPlayerShopBuyRequestResultPlugIn>(
            p => p.ShowResultAsync(seller, result, sold)).ConfigureAwait(false);
        if (sold is null)
        {
            if (result == ItemBuyResult.MoneyOverflowOrNotEnoughSpace && seller.ShopStorage?.GetItem(slot) is { } item
                && buyer.Inventory?.CheckInvSpace(item) is null)
            {
                await buyer.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.InventoryNotEnoughSpace))
                    .ConfigureAwait(false);
            }

            return;
        }

        await seller.InvokeViewPlugInAsync<IItemSoldByPlayerShopPlugIn>(
            p => p.ItemSoldByPlayerShopAsync(slot, buyer)).ConfigureAwait(false);
        await seller.InvokeViewPlugInAsync<IItemRemovedPlugIn>(p => p.RemoveItemAsync(slot)).ConfigureAwait(false);
        buyer.GameContext.PlugInManager.GetPlugInPoint<IItemSoldToOtherPlayerPlugIn>()?.ItemSold(seller, sold, buyer);
        if (!seller.ShopStorage!.Items.Any())
        {
            await this._closeStoreAction.CloseStoreAsync(seller).ConfigureAwait(false);
            return;
        }

        await buyer.InvokeViewPlugInAsync<Views.PlayerShop.IShowShopItemListPlugIn>(
            p => p.ShowShopItemListAsync(seller, true)).ConfigureAwait(false);
    }

    private static ItemBuyResult ValidateParticipants(Player buyer, Player seller, byte slot)
    {
        if (ReferenceEquals(buyer, seller))
        {
            return ItemBuyResult.NameMismatchOrPriceMissing;
        }

        if (!AreParticipantsInSameWorld(buyer, seller))
        {
            return ItemBuyResult.NotAvailable;
        }

        if (buyer.IsTemplatePlayer || seller.IsTemplatePlayer || buyer.BackupInventory is not null
            || seller.BackupInventory is not null)
        {
            return ItemBuyResult.ItemBlock;
        }

        if (seller.ShopStorage is not { StoreOpen: true })
        {
            return ItemBuyResult.ShopNotOpened;
        }

        return slot < InventoryConstants.FirstStoreItemSlotIndex
            ? ItemBuyResult.InvalidShopSlot : ItemBuyResult.Success;
    }

    private static bool AreParticipantsInSameWorld(Player buyer, Player seller)
    {
        return buyer.PlayerState.CurrentState == PlayerState.EnteredWorld
            && seller.PlayerState.CurrentState == PlayerState.EnteredWorld
            && buyer.IsAlive
            && seller.IsAlive
            && buyer.SelectedCharacter is not null
            && seller.SelectedCharacter is not null
            && buyer.CurrentMap is { } buyerMap
            && ReferenceEquals(buyerMap, seller.CurrentMap);
    }

    private static async ValueTask<(ItemBuyResult, Item?)> SettleAsync(Player buyer, Player seller, byte slot)
    {
        if (!AreParticipantsInSameWorld(buyer, seller))
        {
            return (ItemBuyResult.NotAvailable, null);
        }

        if (seller.ShopStorage is not { StoreOpen: true } shop)
        {
            return (ItemBuyResult.ShopNotOpened, null);
        }

        var maxPrice = seller.GameContext.Configuration.MaximumInventoryMoney;
        if (shop.GetItem(slot) is not { StorePrice: int price } item || price <= 0 || price > maxPrice)
        {
            return (ItemBuyResult.NameMismatchOrPriceMissing, null);
        }

        if (buyer.Inventory?.CheckInvSpace(item) is not { } freeSlot
            || (long)seller.Money + price > maxPrice)
        {
            return (ItemBuyResult.MoneyOverflowOrNotEnoughSpace, null);
        }

        // Both player persistence scopes and the store lock are already held. The trade
        // context may only UPDATE a seller item after its original INSERT is durable.
        if (!await SavePurchaseBaselineAsync(buyer, seller).ConfigureAwait(false))
        {
            return (ItemBuyResult.ItemBlock, null);
        }

        if (!buyer.TryRemoveMoney(price))
        {
            return (ItemBuyResult.LackOfMoney, null);
        }

        if (!seller.TryAddMoney(price))
        {
            buyer.TryAddMoney(price);
            return (ItemBuyResult.MoneyOverflowOrNotEnoughSpace, null);
        }

        var sale = new Purchase(buyer, seller, item, slot, freeSlot, price);
        if (!await TransferAsync(sale).ConfigureAwait(false))
        {
            return (ItemBuyResult.ItemBlock, null);
        }

        await SavePlayerAfterPurchaseAsync(buyer).ConfigureAwait(false);
        await SavePlayerAfterPurchaseAsync(seller).ConfigureAwait(false);
        return (ItemBuyResult.Success, item);
    }

    private static async ValueTask<bool> SavePurchaseBaselineAsync(Player buyer, Player seller)
    {
        try
        {
            return await seller.SaveProgressAsync().ConfigureAwait(false)
                && await buyer.SaveProgressAsync().ConfigureAwait(false);
        }
        catch (Exception error)
        {
            buyer.Logger.LogError(error, "Could not persist the original shop item and wallets before settlement.");
            return false;
        }
    }

    private static async ValueTask<bool> TransferAsync(Purchase sale)
    {
        var (buyer, seller, item, originalSlot, destination, price) = sale;
        var detached = false;
        var committed = false;
        try
        {
            using var ledger = seller.GameContext.PersistenceContextProvider.CreateNewTradeContext();
            ledger.Attach(item);
            await RemoveFromShopAsync(seller.ShopStorage!, item).ConfigureAwait(false);
            item.StorePrice = null;
            if (!await buyer.Inventory!.AddItemAsync(destination, item).ConfigureAwait(false))
            {
                return false;
            }

            detached = seller.PersistenceContext.Detach(item);
            buyer.PersistenceContext.Attach(item);
            if (!await RegisterWalletBalanceAsync(ledger, buyer, buyer.Money).ConfigureAwait(false)
                || !await RegisterWalletBalanceAsync(ledger, seller, seller.Money).ConfigureAwait(false))
            {
                return false;
            }

            committed = await ledger.SaveChangesAsync().ConfigureAwait(false);
            return committed;
        }
        catch (Exception error)
        {
            buyer.Logger.LogError(error, "Could not commit the shop transfer at slot {Slot}.", originalSlot);
            return false;
        }
        finally
        {
            if (!committed)
            {
                var moved = ReferenceEquals(buyer.Inventory!.GetItem(destination), item);
                if (moved)
                {
                    buyer.PersistenceContext.Detach(item);
                }

                await RollbackFailedPurchaseAsync(buyer, seller, item, originalSlot, price, moved, detached)
                    .ConfigureAwait(false);
            }
        }
    }

    private sealed record Purchase(Player Buyer, Player Seller, Item Item, byte Slot, byte Destination, int Price);

    private static async ValueTask<bool> RegisterWalletBalanceAsync(IContext itemContext, Player player, int newMoney)
    {
        if (player.SelectedCharacter?.Inventory is not { } inventory)
        {
            return false;
        }

        var storageId = inventory.GetId();
        if (storageId == Guid.Empty)
        {
            return false;
        }

        await itemContext.AttachMoneyBalanceAsync(storageId, newMoney).ConfigureAwait(false);
        return true;
    }

    private static async ValueTask RollbackFailedPurchaseAsync(
        Player buyer,
        Player seller,
        Item item,
        byte originalSlot,
        int itemPrice,
        bool addedToBuyer,
        bool detachedFromSeller)
    {
        if (addedToBuyer && buyer.Inventory is { } buyerInventory)
        {
            await buyerInventory.RemoveItemAsync(item).ConfigureAwait(false);
        }

        if (detachedFromSeller)
        {
            seller.PersistenceContext.Attach(item);
        }

        item.StorePrice = itemPrice;
        item.ItemSlot = originalSlot;

        if (seller.ShopStorage is { } shopStorage && !ReferenceEquals(shopStorage.GetItem(originalSlot), item))
        {
            var restored = shopStorage is ShopStorage concreteShopStorage
                ? await concreteShopStorage.RestoreItemInternalAsync(originalSlot, item).ConfigureAwait(false)
                : await RestoreViaInterfaceAsync(shopStorage, originalSlot, item).ConfigureAwait(false);
            if (!restored && !shopStorage.ItemStorage.Items.Contains(item))
            {
                shopStorage.ItemStorage.Items.Add(item);
                seller.IsEconomyPersistencePending = true;
            }
        }

        if (!buyer.TryAddMoney(itemPrice))
        {
            buyer.Logger.LogError("Could not refund the buyer while compensating a failed shop purchase of item {Item}.", item);
        }

        if (!seller.TryRemoveMoney(itemPrice))
        {
            buyer.Logger.LogError(
                "Could not debit back the seller while compensating a failed shop purchase of item {Item}; manual intervention required.", item);
        }

        await buyer.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync()).ConfigureAwait(false);
        await seller.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync()).ConfigureAwait(false);
    }

    private static ValueTask RemoveFromShopAsync(IShopStorage shopStorage, Item item)
    {
        return shopStorage is ShopStorage concreteShopStorage
            ? concreteShopStorage.RemoveItemInternalAsync(item)
            : shopStorage.RemoveItemAsync(item);
    }

    private static async ValueTask<bool> RestoreViaInterfaceAsync(IShopStorage shopStorage, byte slot, Item item)
    {
        var wasOpen = shopStorage.StoreOpen;
        try
        {
            shopStorage.StoreOpen = false;
            return await shopStorage.AddItemAsync(slot, item).ConfigureAwait(false);
        }
        finally
        {
            shopStorage.StoreOpen = wasOpen;
        }
    }

    private static async ValueTask SavePlayerAfterPurchaseAsync(Player targetPlayer)
    {
        try
        {
            if (!await targetPlayer.SaveProgressAsync().ConfigureAwait(false))
            {
                targetPlayer.IsEconomyPersistencePending = true;
                targetPlayer.Logger.LogWarning(
                    "SaveProgressAsync returned false after committed store purchase for {Player}; marked economy persistence pending.", targetPlayer);
            }
        }
        catch (Exception ex)
        {
            targetPlayer.IsEconomyPersistencePending = true;
            targetPlayer.Logger.LogError(ex,
                "SaveProgressAsync failed after committed store purchase for {Player}; marked economy persistence pending.", targetPlayer);
        }
    }
}
