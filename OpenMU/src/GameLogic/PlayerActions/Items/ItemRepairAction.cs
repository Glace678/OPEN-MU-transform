// <copyright file="ItemRepairAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Items;

using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.Interfaces;

/// <summary>
/// Action to repair an item from the inventory.
/// </summary>
public class ItemRepairAction
{
    /// <summary>
    /// Repairs the item of the specified inventory slot.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="slot">The inventory slot.</param>
    public ValueTask RepairItemAsync(Player player, byte slot)
        => player.RunPersistenceExclusiveAsync(() => this.RepairItemCoreAsync(player, slot));

    /// <summary>
    /// Repairs all equipped items.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <remarks>
    /// The client calculates a sum based on all items in the inventory, even those which are not equipped.
    /// However, it should really just repair the equipped ones.
    /// </remarks>
    public ValueTask RepairAllItemsAsync(Player player)
        => player.RunPersistenceExclusiveAsync(() => this.RepairAllItemsCoreAsync(player));

    private async ValueTask RepairItemCoreAsync(Player player, byte slot)
    {
        using var loggerScope = player.Logger.BeginScope(this.GetType());
        if (slot == InventoryConstants.PetSlot && player.OpenedNpc is null)
        {
            player.Logger.LogWarning(
                "Cheater Warning: Player tried to repair pet slot, without opened NPC. Character: [{0}], Account: [{1}]",
                player.SelectedCharacter?.Name,
                player.Account?.LoginName);
            return;
        }

        var item = player.Inventory?.GetItem(slot);
        if (item is null)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NoItemToRepair)).ConfigureAwait(false);
            player.Logger.LogWarning(
                "RepairItem: Player {0}, Itemslot {1} not filled",
                player.SelectedCharacter?.Name,
                slot);
            return;
        }

        var isSoloTidesNonRepairable = SoloTides.IsEnabled(player.GameContext.Configuration)
            && (item.IsStackable() || item.Definition?.IsAmmunition == true);
        if (isSoloTidesNonRepairable || (byte)item.Durability == item.GetMaximumDurabilityOfOnePiece())
        {
            return;
        }

        if (IsMoneySufficient(player, item))
        {
            item.Durability = item.GetMaximumDurabilityOfOnePiece();
            await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(
                p => p.ItemDurabilityChangedAsync(item, false)).ConfigureAwait(false);
        }
        else
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NotEnoughMoneyToRepair))
                .ConfigureAwait(false);
        }
    }

    private async ValueTask RepairAllItemsCoreAsync(Player player)
    {
        if (player.OpenedNpc?.Definition.MerchantStore is null)
        {
            player.Logger.LogWarning(
                "Player tried to repair all items without an open merchant. Character: [{0}], Account: [{1}]",
                player.SelectedCharacter?.Name,
                player.Account?.LoginName);
            return;
        }

        // TODO: Check if NPC is able to repair all items. Maybe specified by npc dialog type
        var firstSlot = InventoryConstants.FirstEquippableItemSlotIndex;
        var lastSlot = InventoryConstants.LastEquippableItemSlotIndex;
        for (byte i = firstSlot; i <= lastSlot; i++)
        {
            if (i == InventoryConstants.PetSlot)
            {
                // Pets are repaired due pet trainer
                continue;
            }

            var item = player.Inventory?.GetItem(i);
            if (item is null)
            {
                continue;
            }

            var isSoloTidesNonRepairable = SoloTides.IsEnabled(player.GameContext.Configuration)
                && (item.IsStackable() || item.Definition?.IsAmmunition == true);
            if (isSoloTidesNonRepairable || (int)item.Durability == item.GetMaximumDurabilityOfOnePiece())
            {
                continue;
            }

            if (IsMoneySufficient(player, item))
            {
                item.Durability = item.GetMaximumDurabilityOfOnePiece();
                await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(
                    p => p.ItemDurabilityChangedAsync(item, false)).ConfigureAwait(false);
            }
            else
            {
                await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NotEnoughMoneyToRepair))
                    .ConfigureAwait(false);
                break;
            }
        }
    }

    private static bool IsMoneySufficient(Player player, Item item)
    {
        var priceCalculator = new ItemPriceCalculator();
        var npc = player.OpenedNpc?.Definition;
        var hasRepairService = npc?.MerchantStore is not null
            || (npc?.NpcWindow is NpcWindow.PetTrainer && item.IsTrainablePet());
        var price = priceCalculator.CalculateNpcRepairPrice(item, hasRepairService, player.GameContext.Configuration);
        if (price < 0 || price > int.MaxValue)
        {
            player.Logger.LogWarning(
                "Repair price for item {Item} is out of range ({Price}); rejecting the repair.",
                item,
                price);
            return false;
        }

        return player.TryRemoveMoney((int)price);
    }
}
