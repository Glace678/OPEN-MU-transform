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
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.GameLogic.Views.Trade;
using static MUnique.OpenMU.DataModel.InventoryConstants;

/// <summary>
/// Action to move an item between <see cref="Storages"/> or the same storage.
/// </summary>
public partial class MoveItemAction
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
    public ValueTask MoveItemAsync(Player player, byte fromSlot, Storages fromStorage,
        byte toSlot, Storages toStorage)
    {
        var request = new MoveRequest(fromSlot, fromStorage, toSlot, toStorage);
        if (request.UsesTrade)
        {
            var expected = player.TradingPartner;
            return Trade.TradeParticipants.RunAsync(player, expected,
                () => ReferenceEquals(expected, player.TradingPartner)
                    ? this.MoveItemCoreAsync(player, request) : FailedAsync(player, null));
        }

        return player.RunPersistenceExclusiveAsync(() => this.MoveItemCoreAsync(player, request));
    }

    private async ValueTask MoveItemCoreAsync(Player player, MoveRequest request)
    {
        MoveOutcome outcome;
        using (await AcquireStoreLockIfNeededAsync(player, request).ConfigureAwait(false))
        {
            outcome = await this.ExecuteLockedMoveAsync(player, request).ConfigureAwait(false);
        }

        await PublishMoveOutcomeAsync(player, outcome).ConfigureAwait(false);
    }

    private static async ValueTask<IDisposable?> AcquireStoreLockIfNeededAsync(Player player, MoveRequest request)
    {
        if (!request.UsesPersonalStore || player.ShopStorage is not { } shopStorage)
        {
            return null;
        }

        return await shopStorage.StoreLock.LockAsync().ConfigureAwait(false);
    }

    private async ValueTask<MoveOutcome> ExecuteLockedMoveAsync(Player player, MoveRequest request)
    {
        var source = this.GetStorageInfo(player, request.From);
        var target = this.GetStorageInfo(player, request.To);
        var item = source?.Storage.GetItem(request.FromSlot);
        if (!this.IsMoveAllowed(player, request.From, request.To) || item?.Definition is null
            || source is null || target is null
            || (source.Storage == target.Storage && request.FromSlot == request.ToSlot))
        {
            return MoveOutcome.Failed(item);
        }

        var move = new Transfer(request, source, target, item);
        var movement = await this.CanMoveAsync(player, item, request.ToSlot, request.FromSlot, target, source)
            .ConfigureAwait(false);
        if (movement == Movement.None || !CanInitiateMove(player, move))
        {
            return MoveOutcome.Failed(item);
        }

        return await this.ApplyAsync(player, move, movement).ConfigureAwait(false);
    }

    private static async ValueTask PublishMoveOutcomeAsync(Player player, MoveOutcome outcome)
    {
        if (!outcome.Succeeded || outcome.Move is not { } move)
        {
            if (outcome.NotifyFailure)
            {
                await FailedAsync(player, outcome.FailedItem).ConfigureAwait(false);
            }

            return;
        }

        await PublishMovementViewAsync(player, outcome, move).ConfigureAwait(false);

        if (move.Request.UsesTrade && player.TradingPartner is { } partner
            && await partner.PlayerState.TryAdvanceToAsync(PlayerState.TradeOpened).ConfigureAwait(false))
        {
            await partner.InvokeViewPlugInAsync<IChangeTradeButtonStatePlugIn>(
                p => p.ChangeTradeButtonStateAsync(TradeButtonState.Red)).ConfigureAwait(false);
        }

        await NotifyMovedAsync(player, move, outcome.Movement).ConfigureAwait(false);
    }

    private static async ValueTask PublishMovementViewAsync(Player player, MoveOutcome outcome, Transfer move)
    {
        switch (outcome.Movement)
        {
            case Movement.Normal:
                await player.InvokeViewPlugInAsync<Views.Inventory.IItemMovedPlugIn>(
                    p => p.ItemMovedAsync(move.Item, move.Request.ToSlot, move.Request.To)).ConfigureAwait(false);
                await NotifyPartnerAsync(player, move).ConfigureAwait(false);
                break;
            case Movement.PartiallyStack when outcome.Target is { } partialTarget:
                await FailedAsync(player, move.Item).ConfigureAwait(false);
                await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(
                    p => p.ItemDurabilityChangedAsync(move.Item, false)).ConfigureAwait(false);
                await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(
                    p => p.ItemDurabilityChangedAsync(partialTarget, false)).ConfigureAwait(false);
                break;
            case Movement.CompleteStack when outcome.Target is { } stackTarget:
                await FailedAsync(player, move.Item).ConfigureAwait(false);
                await player.InvokeViewPlugInAsync<IItemRemovedPlugIn>(
                    p => p.RemoveItemAsync(outcome.OriginalSlot)).ConfigureAwait(false);
                await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(
                    p => p.ItemDurabilityChangedAsync(stackTarget, false)).ConfigureAwait(false);
                break;
        }
    }

    private static ValueTask FailedAsync(Player player, Item? item)
        => player.InvokeViewPlugInAsync<IItemMoveFailedPlugIn>(p => p.ItemMoveFailedAsync(item));

    private static bool CanInitiateMove(Player player, Transfer move)
    {
        if (move.Request.UsesTrade
            && (player.BackupInventory is null || player.TradingPartner?.BackupInventory is null))
        {
            return false;
        }

        var cancellation = new CancelEventArgs();
        player.GameContext.PlugInManager.GetPlugInPoint<IItemMovingPlugIn>()?.ItemMoving(
            player, move.Item, move.Request.To, move.Request.ToSlot, cancellation);
        return !cancellation.Cancel;
    }

    private async ValueTask<MoveOutcome> ApplyAsync(Player player, Transfer move, Movement movement)
    {
        var target = move.Target.Storage.GetItem(move.Request.ToSlot);
        switch (movement)
        {
            case Movement.Normal:
                return await this.MoveNormalAsync(player, move).ConfigureAwait(false);
            case Movement.PartiallyStack when target is not null:
                PartiallyStack(player, move.Item, target);
                return MoveOutcome.Completed(Movement.PartiallyStack, move, target, move.Item.ItemSlot);
            case Movement.CompleteStack when target is not null:
                return await this.FullStackAsync(player, move, target).ConfigureAwait(false);
            default:
                return MoveOutcome.SilentFailure();
        }
    }

    private static async ValueTask NotifyMovedAsync(Player player, Transfer move, Movement movement)
    {
        var plugins = player.GameContext.PlugInManager;
        if (plugins.GetPlugInPoint<PlugIns.IItemMovedPlugIn>() is { } moved)
        {
            await moved.ItemMovedAsync(player, move.Item).ConfigureAwait(false);
        }

        if (movement != Movement.Normal && move.Target.Storage.GetItem(move.Request.ToSlot) is { } target
            && plugins.GetPlugInPoint<IItemStackedPlugIn>() is { } stacked)
        {
            await stacked.ItemStackedAsync(player, move.Item, target).ConfigureAwait(false);
        }
    }

    private async ValueTask<MoveOutcome> FullStackAsync(Player player, Transfer move, Item target)
    {
        var source = move.Source.Storage;
        var item = move.Item;
        var oldCount = target.Durability;
        var originalSlot = item.ItemSlot;
        var persisted = item.GetId() != Guid.Empty;
        var completed = false;
        try
        {
            target.Durability += item.Durability;
            await source.RemoveItemAsync(item).ConfigureAwait(false);
            // A transient domain item has no row to delete; a refused deletion of a real row is a failure.
            completed = !persisted || await player.PersistenceContext.DeleteAsync(item).ConfigureAwait(false);
        }
        finally
        {
            if (!completed)
            {
                target.Durability = oldCount;
                if (persisted)
                {
                    player.PersistenceContext.Attach(item);
                }

                if (!ReferenceEquals(source.GetItem(originalSlot), item)
                    && !await source.AddItemAsync(originalSlot, item).ConfigureAwait(false))
                {
                    throw new InvalidOperationException("Could not return the failed stack to its original slot.");
                }
            }
        }

        if (!completed)
        {
            return MoveOutcome.Failed(item);
        }

        SoloTidesStarterSupplies.SyncQuiver(player, target);
        return MoveOutcome.Completed(Movement.CompleteStack, move, target, originalSlot);
    }

    private static void PartiallyStack(Player player, Item sourceItem, Item targetItem)
    {
        var partialAmount = (byte)Math.Min(targetItem.Definition!.Durability - targetItem.Durability, sourceItem.Durability);
        targetItem.Durability += partialAmount;
        sourceItem.Durability -= partialAmount;
        SoloTidesStarterSupplies.SyncQuiver(player, sourceItem);
        SoloTidesStarterSupplies.SyncQuiver(player, targetItem);
    }

    private async ValueTask<MoveOutcome> MoveNormalAsync(Player player, Transfer move)
    {
        var request = move.Request;
        var source = move.Source.Storage;
        var target = move.Target.Storage;
        await source.RemoveItemAsync(move.Item).ConfigureAwait(false);
        bool added;
        try
        {
            added = await target.AddItemAsync(request.ToSlot, move.Item).ConfigureAwait(false);
        }
        catch (Exception error)
        {
            player.Logger.LogError(error, "Destination rejected transfer {Request}.", request);
            added = false;
        }

        if (!added)
        {
            await RestoreMoveAsync(player, move).ConfigureAwait(false);
            return MoveOutcome.Failed(move.Item);
        }

        if (request.UsesPersonalStore)
        {
            move.Item.StorePrice = null;
        }

        return MoveOutcome.Completed(Movement.Normal, move, null, request.FromSlot);
    }

    private static async ValueTask RestoreMoveAsync(Player player, Transfer move)
    {
        if (ReferenceEquals(move.Target.Storage.GetItem(move.Request.ToSlot), move.Item))
        {
            await move.Target.Storage.RemoveItemAsync(move.Item).ConfigureAwait(false);
        }

        if (!await move.Source.Storage.AddItemAsync(move.Request.FromSlot, move.Item).ConfigureAwait(false))
        {
            player.IsEconomyPersistencePending = true;
            throw new InvalidOperationException("Source refused the original slot during compensation.");
        }
    }

    private static async ValueTask NotifyPartnerAsync(Player player, Transfer move)
    {
        if (player.TradingPartner is not Player partner || !move.Request.UsesTrade)
        {
            return;
        }

        if (move.Request.From == Storages.Trade)
        {
            await partner.InvokeViewPlugInAsync<ITradeItemDisappearPlugIn>(
                p => p.TradeItemDisappearAsync(move.Request.FromSlot, move.Item)).ConfigureAwait(false);
        }

        if (move.Request.To == Storages.Trade)
        {
            await partner.InvokeViewPlugInAsync<ITradeItemAppearPlugIn>(
                p => p.TradeItemAppearAsync(move.Request.ToSlot, move.Item)).ConfigureAwait(false);
        }
    }

    private sealed record MoveRequest(byte FromSlot, Storages From, byte ToSlot, Storages To)
    {
        public bool UsesTrade => this.From == Storages.Trade || this.To == Storages.Trade;

        public bool UsesPersonalStore => this.From == Storages.PersonalStore || this.To == Storages.PersonalStore;
    }

    private sealed record Transfer(MoveRequest Request, StorageInfo Source, StorageInfo Target, Item Item);

    private sealed record MoveOutcome(
        Movement Movement,
        bool Succeeded,
        bool NotifyFailure,
        Transfer? Move,
        Item? Target,
        byte OriginalSlot,
        Item? FailedItem)
    {
        public static MoveOutcome Failed(Item? item) => new(Movement.None, false, true, null, null, 0, item);

        public static MoveOutcome SilentFailure() => new(Movement.None, false, false, null, null, 0, null);

        public static MoveOutcome Completed(Movement movement, Transfer move, Item? target, byte originalSlot)
            => new(movement, true, false, move, target, originalSlot, null);
    }
}
