// <copyright file="BuyNpcItemAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Items;

using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Inventory;

/// <summary>
/// Action to buy items from a Monster merchant.
/// </summary>
public class BuyNpcItemAction
{
    private readonly CastleSiegeTaxProvider _castleSiegeTaxProvider = new();
    private readonly ItemPriceCalculator _priceCalculator;

    /// <summary>
    /// Initializes a new instance of the <see cref="BuyNpcItemAction"/> class.
    /// </summary>
    public BuyNpcItemAction()
    {
        this._priceCalculator = new ItemPriceCalculator();
    }

    /// <summary>
    /// Buys the item of the specified slot from the <see cref="Player.OpenedNpc"/> merchant store.
    /// </summary>
    /// <param name="player">The player who buys the item.</param>
    /// <param name="slot">The slot of the item.</param>
    public ValueTask BuyItemAsync(Player player, byte slot)
        => player.RunPersistenceExclusiveAsync(() => this.BuyItemCoreAsync(player, slot));

    private static ValueTask NotifyBuyFailedAsync(Player player)
        => player.InvokeViewPlugInAsync<IBuyNpcItemFailedPlugIn>(p => p.BuyNpcItemFailedAsync());

    private async ValueTask BuyItemCoreAsync(Player player, byte slot)
    {
        if (player.OpenedNpc is not { } openedNpc || player.Inventory is null)
        {
            await NotifyBuyFailedAsync(player).ConfigureAwait(false);
            return;
        }

        var npcDefinition = openedNpc.Definition;
        if (npcDefinition?.MerchantStore is null || npcDefinition.MerchantStore.Items.Count == 0)
        {
            await NotifyBuyFailedAsync(player).ConfigureAwait(false);
            return;
        }

        var storeItem = npcDefinition.MerchantStore.Items.FirstOrDefault(i => i.ItemSlot == slot);
        if (storeItem is null)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.ItemUnknown)).ConfigureAwait(false);
            await NotifyBuyFailedAsync(player).ConfigureAwait(false);
            return;
        }

        if (storeItem.IsStackable()
            && player.Inventory.Items.FirstOrDefault(item => storeItem.CanCompletelyStackOn(item)) is { } targetItem)
        {
            await this.BuyStackableItemAsync(player, storeItem, targetItem).ConfigureAwait(false);
            return;
        }

        await this.BuyNewItemAsync(player, storeItem, openedNpc).ConfigureAwait(false);
    }

    private async ValueTask BuyStackableItemAsync(Player player, Item storeItem, Item targetItem)
    {
        if (!await this.CheckMoneyAsync(player, storeItem).ConfigureAwait(false))
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NotEnoughMoney)).ConfigureAwait(false);
            await NotifyBuyFailedAsync(player).ConfigureAwait(false);
            return;
        }

        targetItem.Durability += storeItem.Durability;
        await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(
            p => p.ItemDurabilityChangedAsync(targetItem, false)).ConfigureAwait(false);
        await NotifyBuyFailedAsync(player).ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync()).ConfigureAwait(false);
    }

    private async ValueTask BuyNewItemAsync(Player player, Item storeItem, NonPlayerCharacter openedNpc)
    {
        var toSlot = player.Inventory!.CheckInvSpace(storeItem);
        if (toSlot is null)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.InventoryFull)).ConfigureAwait(false);
            await NotifyBuyFailedAsync(player).ConfigureAwait(false);
            return;
        }

        var targetSlot = toSlot.Value;
        var newItem = player.PersistenceContext.CreateNew<Item>();
        newItem.AssignValues(storeItem);
        newItem.ItemSlot = targetSlot;

        if (!await TryInsertNewItemAsync(player, targetSlot, newItem).ConfigureAwait(false))
        {
            await CleanupFailedPurchaseAsync(player, newItem, removeFromInventory: false).ConfigureAwait(false);
            await NotifyBuyFailedAsync(player).ConfigureAwait(false);
            return;
        }

        if (!await this.TryPayForNewItemAsync(player, storeItem).ConfigureAwait(false))
        {
            await CleanupFailedPurchaseAsync(player, newItem, removeFromInventory: true).ConfigureAwait(false);
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NotEnoughMoney)).ConfigureAwait(false);
            await NotifyBuyFailedAsync(player).ConfigureAwait(false);
            return;
        }

        await player.InvokeViewPlugInAsync<INpcItemBoughtPlugIn>(p => p.NpcItemBoughtAsync(newItem))
            .ConfigureAwait(false);
        player.GameContext.PlugInManager.GetPlugInPoint<IItemBoughtFromMerchantPlugIn>()
            ?.ItemBought(player, newItem, storeItem, openedNpc);
        await player.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync()).ConfigureAwait(false);
    }

    private static async ValueTask<bool> TryInsertNewItemAsync(Player player, byte targetSlot, Item newItem)
    {
        try
        {
            return await player.Inventory!.AddItemAsync(targetSlot, newItem).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogError(ex, "Inserting purchased item into slot {0} failed.", targetSlot);
            return false;
        }
    }

    private async ValueTask<bool> TryPayForNewItemAsync(Player player, Item storeItem)
    {
        try
        {
            return await this.CheckMoneyAsync(player, storeItem).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogError(ex, "Payment failed while purchasing item {0} from NPC.", storeItem);
            return false;
        }
    }

    private static async ValueTask CleanupFailedPurchaseAsync(Player player, Item newItem, bool removeFromInventory)
    {
        try
        {
            if (removeFromInventory || player.Inventory!.Items.Contains(newItem))
            {
                await player.Inventory!.RemoveItemAsync(newItem).ConfigureAwait(false);
                if (player.Inventory.Items.Contains(newItem))
                {
                    throw new InvalidOperationException("Could not remove failed purchase item from inventory.");
                }
            }

            if (!await player.PersistenceContext.DeleteAsync(newItem).ConfigureAwait(false))
            {
                throw new InvalidOperationException("Could not delete failed purchase item from persistence context.");
            }
        }
        catch (Exception error)
        {
            player.IsEconomyPersistencePending = true;
            player.Logger.LogError(error, "Could not clean up failed NPC purchase item {0}.", newItem);
        }
    }

    private ValueTask<bool> CheckMoneyAsync(Player player, Item item)
    {
        var price = this._priceCalculator.CalculateNpcPurchasePrice(item, player.GameContext.Configuration);
        return this._castleSiegeTaxProvider.TryPayStoreCostAsync(player, price);
    }
}
