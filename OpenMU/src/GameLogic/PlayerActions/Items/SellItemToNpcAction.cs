// <copyright file="SellItemToNpcAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Items;

using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Inventory;
/// <summary>
/// Action to sell an item to a npc merchant.
/// </summary>
public class SellItemToNpcAction
{
    private readonly ItemPriceCalculator _itemPriceCalculator;

    /// <summary>
    /// Initializes a new instance of the <see cref="SellItemToNpcAction"/> class.
    /// </summary>
    public SellItemToNpcAction()
    {
        this._itemPriceCalculator = new ItemPriceCalculator(); // TODO: DI? Calculator into gameContext?
    }

    /// <summary>
    /// Sells the item of the specified slot to the npc merchant.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="slot">The slot.</param>
    /// <returns><c>True</c>, if the item was sold; otherwise, <c>false</c>.</returns>
    public ValueTask<bool> SellItemAsync(Player player, byte slot)
        => player.RunPersistenceExclusiveAsync(() => this.SellItemCoreAsync(player, slot));

    private static ValueTask NotifySellResultAsync(Player player, bool success)
        => player.InvokeViewPlugInAsync<IItemSoldToNpcPlugIn>(p => p.ItemSoldToNpcAsync(success));

    private async ValueTask<bool> SellItemCoreAsync(Player player, byte slot)
    {
        using var loggerScope = player.Logger.BeginScope(this.GetType());
        var item = player.Inventory?.GetItem(slot);
        if (item is null)
        {
            player.Logger.LogWarning(
                "Player {0} requested to sell item at slot {1}, but item wasn't found.",
                player,
                slot);
            await NotifySellResultAsync(player, false).ConfigureAwait(false);
            return false;
        }

        if (player.OpenedNpc is not { Definition.MerchantStore: not null } openedNpc)
        {
            player.Logger.LogWarning(
                "Player {0} requested to sell item at slot {1} to an npc, but no merchant store is opened.",
                player,
                slot);
            await NotifySellResultAsync(player, false).ConfigureAwait(false);
            return false;
        }

        if (item.Definition is null
            || (item.Definition.IsBoundToCharacter && (item.Definition.Durability == 0 || item.Durability > 0)))
        {
            await NotifySellResultAsync(player, false).ConfigureAwait(false);
            return false;
        }

        // Item data may forbid selling (quest items, for example). Refuse before any
        // price is calculated so a modified client cannot trade these away for zen.
        if (item.Definition is { IsSellableToNpc: false })
        {
            player.Logger.LogDebug("Player {0} requested to sell non-sellable item {1}.", player, item);
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.ItemCannotBeSoldToNpc))
                .ConfigureAwait(false);
            await NotifySellResultAsync(player, false).ConfigureAwait(false);
            return false;
        }

        return await this.CompleteSaleAsync(player, item, openedNpc).ConfigureAwait(false);
    }

    private async ValueTask<bool> CompleteSaleAsync(Player player, Item item, NonPlayerCharacter openedNpc)
    {
        var configuration = player.GameContext.Configuration;
        var value = this._itemPriceCalculator.CalculateNpcSalePrice(item, configuration);
        if (value is < 0 or > int.MaxValue)
        {
            await NotifySellResultAsync(player, false).ConfigureAwait(false);
            return false;
        }

        var sellingPrice = (int)value;
        player.Logger.LogDebug("Calculated selling price {0} for item {1}", sellingPrice, item);

        var originalSlot = item.ItemSlot;
        var restoreTracking = player.PersistenceContext.CaptureTrackingState(item);
        if (!await TryCommitSaleAsync(player, item, originalSlot, sellingPrice).ConfigureAwait(false))
        {
            await RollbackFailedSaleAsync(player, item, originalSlot, restoreTracking).ConfigureAwait(false);
            await NotifySellResultAsync(player, false).ConfigureAwait(false);
            return false;
        }

        player.Logger.LogDebug("Sold Item {0} for price: {1}", item, sellingPrice);
        await NotifySellResultAsync(player, true).ConfigureAwait(false);
        player.GameContext.PlugInManager.GetPlugInPoint<IItemSoldToMerchantPlugIn>()
            ?.ItemSold(player, item, openedNpc);
        return true;
    }

    private static async ValueTask<bool> TryCommitSaleAsync(
        Player player,
        Item item,
        byte originalSlot,
        int sellingPrice)
    {
        try
        {
            await player.Inventory!.RemoveItemAsync(item).ConfigureAwait(false);
            if (ReferenceEquals(player.Inventory.GetItem(originalSlot), item)
                || player.Inventory.Items.Contains(item))
            {
                player.Logger.LogWarning(
                    "Could not remove item {0} from slot {1} during NPC sale.",
                    item,
                    originalSlot);
                return false;
            }

            if (!await player.PersistenceContext.DeleteAsync(item).ConfigureAwait(false))
            {
                player.Logger.LogWarning("Could not delete sold item {0} from persistence context.", item);
                return false;
            }

            if (!player.TryAddMoney(sellingPrice))
            {
                // The money doesn't fit into the inventory anymore; roll back item removal and report failure.
                player.Logger.LogDebug(
                    "Item {0} not sold, the money of player {1} is at its maximum.",
                    item,
                    player);
                return false;
            }

            return true;
        }
        catch (Exception ex)
        {
            player.Logger.LogError(
                ex,
                "Selling item {0} at slot {1} failed before commitment.",
                item,
                originalSlot);
            return false;
        }
    }

    private static async ValueTask RollbackFailedSaleAsync(
        Player player,
        Item item,
        byte originalSlot,
        Action restoreTracking)
    {
        try
        {
            restoreTracking();
            if (!ReferenceEquals(player.Inventory!.GetItem(originalSlot), item)
                && !await player.Inventory.AddItemAsync(originalSlot, item).ConfigureAwait(false))
            {
                throw new InvalidOperationException(
                    $"Could not restore item to original slot {originalSlot} after failed NPC sale.");
            }
        }
        catch (Exception error)
        {
            player.IsEconomyPersistencePending = true;
            player.Logger.LogError(
                error,
                "Could not restore item {0} to slot {1} after failed NPC sale.",
                item,
                originalSlot);
        }
    }
}
