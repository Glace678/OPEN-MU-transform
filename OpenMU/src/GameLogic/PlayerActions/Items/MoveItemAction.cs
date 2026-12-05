// <copyright file="MoveItemAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Items;

using System.ComponentModel;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.Trade;
using static MUnique.OpenMU.DataModel.InventoryConstants;

/// <summary>
/// Action to move an item between <see cref="Storages"/> or the same storage.
/// </summary>
public class MoveItemAction
{
    private enum Movement
    {
        None,

        Normal,

        PartiallyStack,

        CompleteStack,
    }

    /// <summary>
    /// Moves the item.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="fromSlot">From slot.</param>
    /// <param name="fromStorage">From storage.</param>
    /// <param name="toSlot">To slot.</param>
    /// <param name="toStorage">To storage.</param>
    public async ValueTask MoveItemAsync(Player player, byte fromSlot, Storages fromStorage, byte toSlot, Storages toStorage)
    {
        await player.RunPersistenceExclusiveAsync(async () =>
        {
            await this.MoveItemCoreAsync(player, fromSlot, fromStorage, toSlot, toStorage).ConfigureAwait(false);
        }).ConfigureAwait(false);
    }

    private async ValueTask MoveItemCoreAsync(Player player, byte fromSlot, Storages fromStorage, byte toSlot, Storages toStorage)
    {
        if (!this.IsMoveAllowed(player, fromStorage, toStorage))
        {
            await player.InvokeViewPlugInAsync<IItemMoveFailedPlugIn>(p => p.ItemMoveFailedAsync(null)).ConfigureAwait(false);
            return;
        }

        var fromStorageInfo = this.GetStorageInfo(player, fromStorage);
        var fromItemStorage = fromStorageInfo?.Storage;
        var item = fromItemStorage?.GetItem(fromSlot);

        if (item is null)
        {
            // Item not found
            await player.InvokeViewPlugInAsync<IItemMoveFailedPlugIn>(p => p.ItemMoveFailedAsync(null)).ConfigureAwait(false);
            return;
        }

        var toStorageInfo = this.GetStorageInfo(player, toStorage);
        var toItemStorage = toStorageInfo?.Storage;

        var movement = await this.CanMoveAsync(player, item, toSlot, fromSlot, toStorageInfo, fromStorageInfo).ConfigureAwait(false);
        if (player.TradingPartner is { } partner && (fromStorage == Storages.Trade || toStorage == Storages.Trade))
        {
            if (player.BackupInventory is null || partner.BackupInventory is null)
            {
                movement = Movement.None;
            }
            else if (movement != Movement.None && await partner.PlayerState.TryAdvanceToAsync(PlayerState.TradeOpened)
                .ConfigureAwait(false))
            {
                await partner.InvokeViewPlugInAsync<IChangeTradeButtonStatePlugIn>(p => p.ChangeTradeButtonStateAsync(
                    TradeButtonState.Red)).ConfigureAwait(false);
            }
        }

        if (movement != Movement.None)
        {
            var cancelEventArgs = new CancelEventArgs();
            player.GameContext.PlugInManager.GetPlugInPoint<IItemMovingPlugIn>()?.ItemMoving(player, item, toStorage,
                toSlot, cancelEventArgs);
            if (cancelEventArgs.Cancel)
            {
                movement = Movement.None;
            }
        }

        switch (movement)
        {
            case Movement.Normal:
                await this.MoveNormalAsync(player, fromStorage, fromSlot, toStorage, toSlot, fromItemStorage!, item,
                    toItemStorage!).ConfigureAwait(false);
                break;
            case Movement.PartiallyStack when toItemStorage?.GetItem(toSlot) is { } targetItem:
                await this.PartiallyStackAsync(player, item, targetItem).ConfigureAwait(false);
                break;
            case Movement.CompleteStack when toItemStorage?.GetItem(toSlot) is { } targetItem:
                await this.FullStackAsync(player, fromItemStorage!, item, targetItem).ConfigureAwait(false);
                break;
            default:
                await player.InvokeViewPlugInAsync<IItemMoveFailedPlugIn>(p => p.ItemMoveFailedAsync(item)).ConfigureAwait(false);
                break;
        }

        if (movement is not Movement.None
            && player.GameContext.PlugInManager.GetPlugInPoint<PlugIns.IItemMovedPlugIn>() is { } itemMovedPlugIn)
        {
            await itemMovedPlugIn.ItemMovedAsync(player, item).ConfigureAwait(false);
        }

        if (movement is not (Movement.None or Movement.Normal)
            && toItemStorage?.GetItem(toSlot) is { } target
            && player.GameContext.PlugInManager.GetPlugInPoint<PlugIns.IItemStackedPlugIn>() is { } itemStackedPlugIn)
        {
            await itemStackedPlugIn.ItemStackedAsync(player, item, target).ConfigureAwait(false);
        }
    }

    private async ValueTask FullStackAsync(Player player, IStorage sourceStorage, Item sourceItem, Item targetItem)
    {
        targetItem.Durability += sourceItem.Durability;
        SoloTidesStarterSupplies.SyncQuiver(player, targetItem);
        await sourceStorage.RemoveItemAsync(sourceItem).ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<IItemMoveFailedPlugIn>(p => p.ItemMoveFailedAsync(sourceItem)).ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<Views.Inventory.IItemRemovedPlugIn>(p => p.RemoveItemAsync(
            sourceItem.ItemSlot)).ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(p => p.ItemDurabilityChangedAsync(targetItem,
            false)).ConfigureAwait(false);
    }

    private async ValueTask PartiallyStackAsync(Player player, Item sourceItem, Item targetItem)
    {
        var partialAmount = (byte)Math.Min(targetItem.Definition!.Durability - targetItem.Durability, sourceItem.Durability);
        targetItem.Durability += partialAmount;
        sourceItem.Durability -= partialAmount;
        SoloTidesStarterSupplies.SyncQuiver(player, sourceItem);
        SoloTidesStarterSupplies.SyncQuiver(player, targetItem);
        await player.InvokeViewPlugInAsync<IItemMoveFailedPlugIn>(p => p.ItemMoveFailedAsync(sourceItem)).ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(p => p.ItemDurabilityChangedAsync(sourceItem,
            false)).ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(p => p.ItemDurabilityChangedAsync(targetItem,
            false)).ConfigureAwait(false);
    }

    private async ValueTask MoveNormalAsync(Player player, Storages fromStorage, byte fromSlot, Storages toStorage,
        byte toSlot, IStorage fromItemStorage, Item item, IStorage toItemStorage)
    {
        await fromItemStorage.RemoveItemAsync(item).ConfigureAwait(false);
        var addedToTarget = false;
        try
        {
            addedToTarget = await toItemStorage.AddItemAsync(toSlot, item).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogError(ex,
                "Unexpected exception while adding item {Item} to target storage {ToStorage} at slot {ToSlot}.", item,
                toStorage, toSlot);
        }

        if (!addedToTarget)
        {
            var restoredToOriginalSlot = await fromItemStorage.AddItemAsync(fromSlot, item).ConfigureAwait(false);
            if (!restoredToOriginalSlot)
            {
                var restoredToAnySlot = await fromItemStorage.AddItemAsync(item).ConfigureAwait(false);
                if (!restoredToAnySlot && !fromItemStorage.ItemStorage.Items.Contains(item))
                {
                    item.ItemSlot = fromSlot;
                    fromItemStorage.ItemStorage.Items.Add(item);
                    player.IsEconomyPersistencePending = true;
                }

                player.Logger.LogCritical(
                    "Inconsistent inventory state after failed item move rollback. Player: {player}, fromStorage: {fromStorage}, fromSlot: {fromSlot}, toStorage: {toStorage}, toSlot: {toSlot}, item: {item}, restoredToAnySlot: {restoredToAnySlot}",
                    player,
                    fromStorage,
                    fromSlot,
                    toStorage,
                    toSlot,
                    item,
                    restoredToAnySlot);
                await player.InvokeViewPlugInAsync<IUpdateInventoryListPlugIn>(p => p.UpdateInventoryListAsync()).ConfigureAwait(false);
            }

            await player.InvokeViewPlugInAsync<IItemMoveFailedPlugIn>(p => p.ItemMoveFailedAsync(item)).ConfigureAwait(false);
            return;
        }

        await player.InvokeViewPlugInAsync<Views.Inventory.IItemMovedPlugIn>(p => p.ItemMovedAsync(item, toSlot,
            toStorage)).ConfigureAwait(false);
        var isTradeOngoing = player.PlayerState.CurrentState == PlayerState.TradeOpened
                             || player.PlayerState.CurrentState == PlayerState.TradeButtonPressed;
        var isItemMovedToOrFromTrade = toItemStorage == player.TemporaryStorage || fromItemStorage == player.TemporaryStorage;
        if (isTradeOngoing && isItemMovedToOrFromTrade && player.TradingPartner is Player tradingPartner)
        {
            // When Trading, send update to Trading-Partner
            if (fromItemStorage == player.TemporaryStorage)
            {
                await tradingPartner.InvokeViewPlugInAsync<ITradeItemDisappearPlugIn>(p => p.TradeItemDisappearAsync(
                    fromSlot, item)).ConfigureAwait(false);
            }

            if (toItemStorage == player.TemporaryStorage)
            {
                await tradingPartner.InvokeViewPlugInAsync<ITradeItemAppearPlugIn>(p => p.TradeItemAppearAsync(toSlot,
                    item)).ConfigureAwait(false);
            }
        }
    }

    /// <summary>
    /// Gets the storage information.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="storageType">Type of the storage.</param>
    /// <returns>The information about the requested storage for the specified player.</returns>
    /// <remarks>
    /// For extended inventories and vaults, this is simplified!
    /// The client would prevent storing an item across boundaries, the
    /// server wouldn't.
    /// </remarks>
    private StorageInfo? GetStorageInfo(Player player, Storages storageType)
    {
        StorageInfo? result;
        switch (storageType)
        {
            case Storages.Inventory when player.Inventory is not null:
                result = new StorageInfo(
                    player.Inventory,
                    (byte)(InventoryRows + (player.SelectedCharacter!.InventoryExtensions * RowsOfOneExtension)),
                    EquippableSlotsCount,
                    (byte)(EquippableSlotsCount + player.InventorySize));
                break;
            case Storages.PersonalStore when player.ShopStorage is not null:
                result = new StorageInfo(
                    player.ShopStorage,
                    StoreRows,
                    FirstStoreItemSlotIndex,
                    (byte)(FirstStoreItemSlotIndex + StoreSize));
                break;
            case Storages.Vault when player.Vault is not null:
                var warehouseSize = player.Account!.IsVaultExtended ? WarehouseSize * 2 : WarehouseSize;
                var warehouseRows = (byte)(WarehouseRows * 2);
                result = new StorageInfo(player.Vault, warehouseRows, 0, (byte)warehouseSize);
                break;
            case Storages.Trade:
            case Storages.ChaosMachine:
            case Storages.PetTrainer:
            case Storages.Refinery:
            case Storages.Smelting:
            case Storages.ItemRestore:
            case Storages.ChaosCardMaster:
            case Storages.CherryBlossomSpirit:
            case Storages.SeedCrafting:
            case Storages.SeedSphereCrafting:
            case Storages.SeedMountCrafting:
            case Storages.SeedUnmountCrafting:
                if (player.TemporaryStorage is not null)
                {
                    result = new StorageInfo(player.TemporaryStorage, TemporaryStorageRows, 0, TemporaryStorageSize);
                }
                else
                {
                    result = null;
                }

                break;
            default:
                result = null;
                player.Logger.LogError($"Moving to {storageType} is not implemented.");
                break;
        }

        return result;
    }

    private static bool IsPlainQuiver(Item item) =>
        !item.HasSkill && item.SocketCount == 0 && item.ItemOptions.Count == 0 && item.ItemSetGroups.Count == 0;

    private async ValueTask<Movement> CanMoveAsync(Player player, Item item, byte toSlot, byte fromSlot,
        StorageInfo? toStorage, StorageInfo? fromStorage)
    {
        if (toStorage is null || fromStorage is null)
        {
            return Movement.None;
        }

        if (fromStorage.Storage == player.Vault
            && toStorage.Storage == player.Inventory
            && player.IsVaultLocked)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.TheVaultIsLocked)).ConfigureAwait(false);
            return Movement.None;
        }

        var storage = toStorage.Storage;
        if (toStorage.Storage == player.Inventory && toSlot <= LastEquippableItemSlotIndex)
        {
            var itemDefinition = item.Definition;
            // Keep all normal equipment replacement restrictions. The campaign permits the
            // player to refill a matching quiver from their own backpack without unequipping it.
            if (fromStorage.Storage == player.Inventory && fromSlot > LastEquippableItemSlotIndex
                && itemDefinition is { IsAmmunition: true, Group: 4, Number: 7 or 15 }
                && SoloTides.IsEnabled(player.GameContext.Configuration)
                && storage.GetItem(toSlot) is { } equippedAmmo
                && ReferenceEquals(equippedAmmo, player.Inventory?.EquippedAmmunitionItem))
            {
                // Arrows are wearable items, so the ordinary consumable-stack helpers
                // deliberately reject them. Respect the existing quiver's actual capacity.
                if (item.IsSameItemAs(equippedAmmo) && IsPlainQuiver(item) && IsPlainQuiver(equippedAmmo)
                    && item.Durability is > 0 and <= byte.MaxValue
                    && equippedAmmo.Durability >= 0 && equippedAmmo.Durability < itemDefinition.Durability)
                {
                    return item.Durability + equippedAmmo.Durability <= itemDefinition.Durability
                        ? Movement.CompleteStack
                        : Movement.PartiallyStack;
                }
            }

            if (storage.GetItem(toSlot) != null || itemDefinition?.ItemSlot is null)
            {
                return Movement.None;
            }

            if (player.CurrentMiniGame is { } miniGame
                && !miniGame.IsItemAllowedToEquip(item))
            {
                await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.CantEquipItemDuringEvent)).ConfigureAwait(false);
                return Movement.None;
            }

            if (itemDefinition.ItemSlot.ItemSlots.Contains(toSlot) &&
                player.CompliesRequirements(item))
            {
                if (itemDefinition.ConflictsWithEquippedHands(storage, toSlot))
                {
                    // Attempting to equip a two-handed item to the left hand slot when a shield is in the right hand slot,
                    // or trying to equip a one-handed weapon or shield to the right hand slot when a two-handed item is in the left hand slot.
                    return Movement.None;
                }

                return Movement.Normal;
            }

            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.YouCantWearThisItem)).ConfigureAwait(false);
            return Movement.None;
        }

        if (item.Definition!.IsBoundToCharacter && toStorage != fromStorage)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.ItemIsBoundToInventoryOfCharacter)).ConfigureAwait(false);
            return Movement.None;
        }

        return this.ItemFitsAtNewLocation(player, item, toSlot, fromSlot, toStorage, fromStorage);
    }

    private Movement ItemFitsAtNewLocation(Player player, Item item, byte toSlot, byte fromSlot, StorageInfo toStorage,
        StorageInfo fromStorage)
    {
        var targetItem = toStorage.Storage.GetItem(toSlot);
        if (targetItem != null)
        {
            var insidePlayerInventory = toStorage.Storage == player.Inventory && fromStorage.Storage == player.Inventory;
            if (!insidePlayerInventory)
            {
                return Movement.None;
            }

            if (item.CanCompletelyStackOn(targetItem))
            {
                return Movement.CompleteStack;
            }

            if (item.CanPartiallyStackOn(targetItem))
            {
                return Movement.PartiallyStack;
            }

            return Movement.None;
        }

        // Build an array, and set true, where an item is blocking a place.
        bool sameStorage = toStorage.Storage == fromStorage.Storage;

        bool[,] usedSlots = new bool[toStorage.Rows, RowSize];

        for (var i = toStorage.StartIndex; i < toStorage.EndIndex; i++)
        {
            if (i == fromSlot && sameStorage)
            {
                continue; // to make sure that the same item is not blocking itself
            }

            var blockingItem = toStorage.Storage.GetItem(i);
            if (blockingItem is null)
            {
                continue; // no item is blocking the slot
            }

            this.SetUsedSlots(toStorage, blockingItem, usedSlots);
        }

        return this.IsTargetSlotBlocked(item, toSlot, toStorage, usedSlots) ? Movement.None : Movement.Normal;
    }

    private bool IsTargetSlotBlocked(Item item, byte toSlot, StorageInfo toStorage, bool[,] usedSlots)
    {
        // A1-M1: a target slot below the storage start index (a small/raw client-supplied toSlot)
        // would make rowIndex/columnIndex negative; the upper-bound checks below would not catch that
        // and usedSlots[r, c] would throw IndexOutOfRangeException. Treat it as a blocked/invalid move.
        if (toSlot < toStorage.StartIndex)
        {
            return true;
        }

        int rowIndex = (toSlot - toStorage.StartIndex) / RowSize;
        int columnIndex = (toSlot - toStorage.StartIndex) % RowSize;

        if (rowIndex + item.Definition!.Height > usedSlots.GetLength(0))
        {
            return true;
        }

        if (columnIndex + item.Definition.Width > usedSlots.GetLength(1))
        {
            return true;
        }

        for (int r = rowIndex; r < rowIndex + item.Definition!.Height; r++)
        {
            for (int c = columnIndex; c < columnIndex + item.Definition.Width; c++)
            {
                if (usedSlots[r, c])
                {
                    return true;
                }
            }
        }

        return false;
    }

    private void SetUsedSlots(StorageInfo toStorage, Item blockingItem, bool[,] usedSlots)
    {
        int columnIndex = (blockingItem.ItemSlot - toStorage.StartIndex) % RowSize;
        int rowIndex = (blockingItem.ItemSlot - toStorage.StartIndex) / RowSize;

        // Set all taken slots of this item to true
        for (int r = rowIndex; r < rowIndex + blockingItem.Definition!.Height; r++)
        {
            for (int c = columnIndex; c < columnIndex + blockingItem.Definition.Width; c++)
            {
                usedSlots[r, c] = true;
            }
        }
    }

    private bool IsMoveAllowed(Player player, Storages fromStorage, Storages toStorage)
    {
        if (player.SelectedCharacter is null)
        {
            return false;
        }

        // GAP-FU-03: while the personal store is open, the shop storage must not be
        // moved around out of band; buyers and sellers serialize on StoreLock.
        if ((player.ShopStorage?.StoreOpen ?? false)
            && (fromStorage == Storages.PersonalStore || toStorage == Storages.PersonalStore))
        {
            return false;
        }

        return this.IsStorageContextAllowed(player, fromStorage)
               && this.IsStorageContextAllowed(player, toStorage);
    }

    private bool IsStorageContextAllowed(Player player, Storages storage)
    {
        var state = player.PlayerState.CurrentState;
        var openedWindow = player.OpenedNpc?.Definition.NpcWindow;

        return storage switch
        {
            Storages.Inventory => state == PlayerState.EnteredWorld
                                  || state == PlayerState.NpcDialogOpened
                                  || state == PlayerState.TradeOpened,
            Storages.PersonalStore => state == PlayerState.EnteredWorld,
            Storages.Vault => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.VaultStorage,
            Storages.Trade => state == PlayerState.TradeOpened,
            Storages.ChaosMachine => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.ChaosMachine,
            Storages.PetTrainer => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.PetTrainer,
            Storages.Refinery => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.ElphisRefinery,
            Storages.Smelting => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.RefineStoneMaking,
            Storages.ItemRestore => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.RemoveJohOption,
            Storages.ChaosCardMaster => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.ChaosCardCombination,
            Storages.CherryBlossomSpirit => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.CherryBlossomBranchesAssembly,
            Storages.SeedCrafting => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.SeedMaster,
            Storages.SeedSphereCrafting => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.SeedMaster,
            Storages.SeedMountCrafting => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.SeedResearcher,
            Storages.SeedUnmountCrafting => state == PlayerState.NpcDialogOpened && openedWindow == NpcWindow.SeedResearcher,
            _ => false,
        };
    }

    private record StorageInfo(IStorage Storage, byte Rows, byte StartIndex, byte EndIndex);
}
