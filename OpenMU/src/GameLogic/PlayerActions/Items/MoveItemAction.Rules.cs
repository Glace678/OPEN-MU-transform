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

// 入口：MoveItemAsync；上游：物品操作；下游：仓库；不变量：先验证格子，再移动。
public partial class MoveItemAction
{
    private static bool IsPlainQuiver(Item item) =>
        !item.HasSkill && item.SocketCount == 0 && item.ItemOptions.Count == 0 && item.ItemSetGroups.Count == 0;

    private static bool IsStackingBlocked(Player player) =>
        player.BackupInventory is not null || player.PlayerState.CurrentState == PlayerState.TradeOpened;

    private async ValueTask<Movement> CanMoveAsync(Player player, Item item, byte toSlot, byte fromSlot,
        StorageInfo? toStorage, StorageInfo? fromStorage)
    {
        if (toStorage is null || fromStorage is null)
        {
            return Movement.None;
        }

        if (player.IsVaultLocked && (fromStorage.Storage == player.Vault || toStorage.Storage == player.Vault))
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.TheVaultIsLocked)).ConfigureAwait(false);
            return Movement.None;
        }

        if (toStorage.Storage == player.Inventory && toSlot <= LastEquippableItemSlotIndex)
        {
            return await this.EquipAsync(player, item, toSlot, fromSlot, fromStorage).ConfigureAwait(false);
        }

        if (item.Definition!.IsBoundToCharacter && toStorage.Storage != fromStorage.Storage)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.ItemIsBoundToInventoryOfCharacter))
                .ConfigureAwait(false);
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
            var insidePlayerInventory = toStorage.Storage == player.Inventory
                && fromStorage.Storage == player.Inventory;
            if (!insidePlayerInventory || IsStackingBlocked(player))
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

            var blockingItem = toStorage.Storage.GetItem((byte)i);
            if (blockingItem is null)
            {
                continue; // no item is blocking the slot
            }

            if (!this.TryMarkOccupied(toStorage, blockingItem, usedSlots))
            {
                return Movement.None;
            }
        }

        return this.IsTargetSlotBlocked(item, toSlot, toStorage, usedSlots) ? Movement.None : Movement.Normal;
    }

    private bool IsTargetSlotBlocked(Item item, byte toSlot, StorageInfo toStorage, bool[,] usedSlots)
    {
        // A1-M1: a target slot below the storage start index (a small/raw client-supplied toSlot)
        // would make rowIndex/columnIndex negative; the upper-bound checks below would not catch that
        // and usedSlots[r, c] would throw IndexOutOfRangeException. Treat it as a blocked/invalid move.
        if (toSlot < toStorage.StartIndex || toSlot >= toStorage.EndIndex)
        {
            return true;
        }

        int rowIndex = (toSlot - toStorage.StartIndex) / RowSize;
        int columnIndex = (toSlot - toStorage.StartIndex) % RowSize;

        var (width, height) = Storage.GetFootprint(item);
        if (width == 0 || height == 0
            || rowIndex + height > usedSlots.GetLength(0))
        {
            return true;
        }

        if (columnIndex + width > usedSlots.GetLength(1))
        {
            return true;
        }

        for (int r = rowIndex; r < rowIndex + height; r++)
        {
            for (int c = columnIndex; c < columnIndex + width; c++)
            {
                if (usedSlots[r, c])
                {
                    return true;
                }
            }
        }

        return false;
    }

    private bool TryMarkOccupied(StorageInfo toStorage, Item blockingItem, bool[,] usedSlots)
    {
        int columnIndex = (blockingItem.ItemSlot - toStorage.StartIndex) % RowSize;
        int rowIndex = (blockingItem.ItemSlot - toStorage.StartIndex) / RowSize;

        var (width, height) = Storage.GetFootprint(blockingItem);
        if (blockingItem.ItemSlot < toStorage.StartIndex || width == 0 || height == 0
            || rowIndex + height > usedSlots.GetLength(0)
            || columnIndex + width > usedSlots.GetLength(1))
        {
            return false;
        }

        // Set all taken slots of this item to true
        for (int r = rowIndex; r < rowIndex + height; r++)
        {
            for (int c = columnIndex; c < columnIndex + width; c++)
            {
                usedSlots[r, c] = true;
            }
        }

        return true;
    }

    private async ValueTask<Movement> EquipAsync(Player player, Item item, byte toSlot, byte fromSlot,
        StorageInfo source)
    {
        var storage = player.Inventory!;
        var itemDefinition = item.Definition!;
        if (!IsStackingBlocked(player)
            && source.Storage == storage && fromSlot > LastEquippableItemSlotIndex
            && itemDefinition is { IsAmmunition: true, Group: 4, Number: 7 or 15 }
            && SoloTides.IsEnabled(player.GameContext.Configuration)
            && storage.GetItem(toSlot) is { } ammo && ReferenceEquals(ammo, storage.EquippedAmmunitionItem)
            && item.IsSameItemAs(ammo) && IsPlainQuiver(item) && IsPlainQuiver(ammo)
            && item.Durability is > 0 and <= byte.MaxValue
            && ammo.Durability >= 0 && ammo.Durability < itemDefinition.Durability)
        {
            return item.Durability + ammo.Durability <= itemDefinition.Durability
                ? Movement.CompleteStack : Movement.PartiallyStack;
        }

        if (storage.GetItem(toSlot) is not null || itemDefinition.ItemSlot is null)
        {
            return Movement.None;
        }

        if (player.CurrentMiniGame is { } game && !game.IsItemAllowedToEquip(item))
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.CantEquipItemDuringEvent))
                .ConfigureAwait(false);
            return Movement.None;
        }

        if (!itemDefinition.ItemSlot.ItemSlots.Contains(toSlot) || !player.CompliesRequirements(item))
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.YouCantWearThisItem)).ConfigureAwait(false);
            return Movement.None;
        }

        return itemDefinition.ConflictsWithEquippedHands(storage, toSlot) ? Movement.None : Movement.Normal;
    }

}
