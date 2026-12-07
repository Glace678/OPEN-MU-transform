// <copyright file="DropItemAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Items;

using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.Pathfinding;
using static MUnique.OpenMU.GameLogic.PlugIns.IItemDropPlugIn;

/// <summary>
/// Action to drop an item from the inventory to the floor.
/// </summary>
public class DropItemAction
{
    /// <summary>
    /// Drops the item.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="slot">The slot.</param>
    /// <param name="target">The target coordinates.</param>
    public ValueTask DropItemAsync(Player player, byte slot, Point target)
        => player.RunPersistenceExclusiveAsync(() => this.DropFromSlotAsync(player, slot, target));

    private async ValueTask DropFromSlotAsync(Player player, byte slot, Point target)
    {
        var item = player.Inventory?.GetItem(slot);

        if (item?.Definition is null || player.BackupInventory is not null
            || player.PlayerState.CurrentState == PlayerState.TradeOpened
            || player.PlayerState.CurrentState == PlayerState.TradeButtonPressed
            || !(player.CurrentMap?.Terrain.WalkMap[target.X, target.Y] ?? false))
        {
            await player.InvokeViewPlugInAsync<IItemDropResultPlugIn>(p => p.ItemDropResultAsync(slot, false)).ConfigureAwait(false);
            return;
        }

        if (player.IsTemplatePlayer)
        {
            player.Logger.LogWarning("Can't drop items of a template account.");
            await player.InvokeViewPlugInAsync<IItemDropResultPlugIn>(p => p.ItemDropResultAsync(slot, false)).ConfigureAwait(false);
            return;
        }

        if (player.GameContext.PlugInManager.GetPlugInPoint<IItemDropPlugIn>() is { } plugInPoint)
        {
            var dropArguments = new ItemDropArguments();
            await plugInPoint.HandleItemDropAsync(player, item, target, dropArguments).ConfigureAwait(false);
            if (dropArguments.Cancel)
            {
                // If we're here, that means that a plugin has handled the drop request.
                // Now, we have to decide if we should remove the item from the inventory or not.
                if (dropArguments.Success)
                {
                    await this.RemoveItemFromInventoryAsync(player, item).ConfigureAwait(false);
                    await player.PersistenceContext.DeleteAsync(item).ConfigureAwait(false);
                }
                else
                {
                    await player.InvokeViewPlugInAsync<IItemDropResultPlugIn>(p => p.ItemDropResultAsync(slot, false))
                        .ConfigureAwait(false);
                }

                return;
            }
        }

        await this.DropItemAsync(player, item, target).ConfigureAwait(false);
    }

    private async ValueTask DropItemAsync(Player player, Item item, Point target)
    {
        var owners = item.Definition!.IsBoundToCharacter
            ? player.GetAsEnumerable()
            : player.Party?.PartyList.AsEnumerable() ?? player.GetAsEnumerable();

        var inventory = player.Inventory!;
        var slot = item.ItemSlot;
        var map = player.CurrentMap!;
        var detached = false;
        var placed = false;
        await inventory.RemoveItemAsync(item).ConfigureAwait(false);
        try
        {
            if (!await player.SaveProgressAsync().ConfigureAwait(false))
            {
                return;
            }

            detached = player.PersistenceContext.Detach(item);
            var drop = new DroppedItem(item, target, map, player, owners, detached);
            try
            {
                await map.AddAsync(drop).ConfigureAwait(false);
                placed = true;
            }
            finally
            {
                if (!placed)
                {
                    await drop.DisposeAsync().ConfigureAwait(false);
                }
            }
        }
        finally
        {
            if (!placed)
            {
                if (detached)
                {
                    player.PersistenceContext.Attach(item);
                }

                player.IsEconomyPersistencePending = true;
                if (!await inventory.AddItemAsync(slot, item).ConfigureAwait(false))
                {
                    throw new InvalidOperationException("Could not restore the dropped item to its original slot.");
                }
            }

            await player.InvokeViewPlugInAsync<IItemDropResultPlugIn>(p => p.ItemDropResultAsync(slot, placed))
                .ConfigureAwait(false);
        }
    }

    private async ValueTask RemoveItemFromInventoryAsync(Player player, Item item)
    {
        await player.Inventory!.RemoveItemAsync(item).ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<IItemDropResultPlugIn>(p => p.ItemDropResultAsync(item.ItemSlot, true)).ConfigureAwait(false);
    }
}
