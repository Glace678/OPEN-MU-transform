// <copyright file="MoveItemAction.Storages.cs" company="MUnique">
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
    /// <summary>
    /// Gets the storage information.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="storageType">Type of the storage.</param>
    /// <returns>The information about the requested storage for the specified player.</returns>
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
                var warehouseRows = warehouseSize / RowSize;
                result = new StorageInfo(player.Vault, warehouseRows, 0, warehouseSize);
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

        bool IsDialog(NpcWindow window) => state == PlayerState.NpcDialogOpened && openedWindow == window;

        return storage switch
        {
            Storages.Inventory => state == PlayerState.EnteredWorld
                                  || state == PlayerState.NpcDialogOpened
                                  || state == PlayerState.TradeOpened,
            Storages.PersonalStore => state == PlayerState.EnteredWorld,
            Storages.Vault => IsDialog(NpcWindow.VaultStorage),
            Storages.Trade => state == PlayerState.TradeOpened,
            Storages.ChaosMachine => IsDialog(NpcWindow.ChaosMachine),
            Storages.PetTrainer => IsDialog(NpcWindow.PetTrainer),
            Storages.Refinery => IsDialog(NpcWindow.ElphisRefinery),
            Storages.Smelting => IsDialog(NpcWindow.RefineStoneMaking),
            Storages.ItemRestore => IsDialog(NpcWindow.RemoveJohOption),
            Storages.ChaosCardMaster => IsDialog(NpcWindow.ChaosCardCombination),
            Storages.CherryBlossomSpirit => IsDialog(NpcWindow.CherryBlossomBranchesAssembly),
            Storages.SeedCrafting => IsDialog(NpcWindow.SeedMaster),
            Storages.SeedSphereCrafting => IsDialog(NpcWindow.SeedMaster),
            Storages.SeedMountCrafting => IsDialog(NpcWindow.SeedResearcher),
            Storages.SeedUnmountCrafting => IsDialog(NpcWindow.SeedResearcher),
            _ => false,
        };
    }

    private sealed record StorageInfo(IStorage Storage, int Rows, int StartIndex, int EndIndex);
}
