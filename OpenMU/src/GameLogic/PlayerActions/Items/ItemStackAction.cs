// <copyright file="ItemStackAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Items;

using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.Persistence;

/// <summary>
/// Action to stack items.
/// </summary>
public class ItemStackAction
{
    private const int CombineFeePerTen = 500_000;
    private const int DismantleFee = 1_000_000;

    /// <summary>
    /// Stacks several items to one stacked item.
    /// </summary>
    /// <param name="player">The player that is stacking.</param>
    /// <param name="stackId">The id of the stacking.</param>
    /// <param name="stackSize">The size of the requested stack.</param>
    public ValueTask StackItemsAsync(Player player, byte stackId, byte stackSize)
        => player.RunPersistenceExclusiveAsync(() => this.CombineAsync(player, stackId, stackSize));

    private async ValueTask CombineAsync(Player player, byte stackId, byte size)
    {
        if (!this.IsCorrectNpcOpened(player) || size is not (10 or 20 or 30) || player.Inventory is null
            || this.GetJewelMix(stackId, player) is not { MixedJewel: { } output } mix)
        {
            return;
        }

        var inputs = player.Inventory.Items.Where(i => i.Definition == mix.SingleJewel).Take(size).ToArray();
        if (inputs.Length != size)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.YouLackOfJewels)).ConfigureAwait(false);
            return;
        }

        await ExchangeAsync(player, inputs, output, (byte)((size / 10) - 1), 1, GetCombineFee(size))
            .ConfigureAwait(false);
    }

    /// <summary>Redeems a stack of jewels at the Lahap NPC.</summary>
    public async ValueTask UnstackItemsAsync(Player player, byte stackId, byte slot)
    {
        if (!await player.RunPersistenceExclusiveAsync(() => this.DismantleAsync(player, stackId, slot))
                .ConfigureAwait(false))
        {
            await player.DisconnectAsync().ConfigureAwait(false);
        }
    }

    private async ValueTask<bool> DismantleAsync(Player player, byte stackId, byte slot)
    {
        if (!this.IsCorrectNpcOpened(player))
        {
            return false;
        }

        if (this.GetJewelMix(stackId, player) is not { SingleJewel: { } output } mix)
        {
            return true;
        }

        if (player.Inventory?.GetItem(slot) is not { } stack)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.StackedJewelNotFound))
                .ConfigureAwait(false);
            return true;
        }

        if (stack.Definition != mix.MixedJewel || stack.Level > 2)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.SelectedItemIsNotStackedJewel))
                .ConfigureAwait(false);
            return true;
        }

        await ExchangeAsync(player, [stack], output, 0, (stack.Level + 1) * 10, DismantleFee).ConfigureAwait(false);
        return true;
    }

    private static async ValueTask ExchangeAsync(Player player, Item[] inputs, ItemDefinition output,
        byte level, int count, int baseCost)
    {
        var inventory = player.Inventory!;
        var slots = inventory.FreeSlots.Concat(inputs.Select(i => i.ItemSlot)).Distinct().Take(count).ToArray();
        if (slots.Length != count || output.Width != 1 || output.Height != 1)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.InventoryNotEnoughSpace))
                .ConfigureAwait(false);
            return;
        }

        var restoreInputs = inputs.Select(player.PersistenceContext.CaptureTrackingState).ToArray();
        var fee = (int)SoloBalance.ScalePrice(baseCost, player.GameContext.Configuration);
        if (!player.TryRemoveMoney(fee))
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NotEnoughMoney)).ConfigureAwait(false);
            return;
        }

        var created = new List<Item>(count);
        var committed = false;
        try
        {
            foreach (var jewel in inputs)
            {
                await inventory.RemoveItemAsync(jewel).ConfigureAwait(false);
            }

            foreach (var slot in slots)
            {
                var product = player.PersistenceContext.CreateNew<Item>();
                created.Add(product);
                product.Definition = output;
                product.Level = level;
                product.Durability = 1;
                if (!await inventory.AddItemAsync(slot, product).ConfigureAwait(false))
                {
                    return;
                }
            }

            foreach (var jewel in inputs)
            {
                if (jewel.GetId() == Guid.Empty)
                {
                    continue;
                }

                if (!await player.PersistenceContext.DeleteAsync(jewel).ConfigureAwait(false))
                {
                    return;
                }
            }

            committed = await player.SaveProgressAsync().ConfigureAwait(false);
            if (!committed)
            {
                return;
            }
        }
        catch (Exception ex)
        {
            player.Logger.LogError(ex, "Jewel conversion failed before commitment.");
            return;
        }
        finally
        {
            if (!committed)
            {
                try
                {
                    await RestoreExchangeAsync(player, inputs, created, restoreInputs, fee).ConfigureAwait(false);
                }
                catch (Exception error)
                {
                    player.IsEconomyPersistencePending = true;
                    player.Logger.LogError(error, "Could not complete jewel conversion compensation.");
                }
            }
        }

        await player.InvokeViewPlugInAsync<IUpdateInventoryListPlugIn>(p => p.UpdateInventoryListAsync())
            .ConfigureAwait(false);
    }

    private static async ValueTask RestoreExchangeAsync(Player player, Item[] inputs, List<Item> created,
        Action[] restoreInputs, int fee)
    {
        foreach (var product in created)
        {
            await player.Inventory!.RemoveItemAsync(product).ConfigureAwait(false);
            await player.PersistenceContext.DeleteAsync(product).ConfigureAwait(false);
        }

        foreach (var restore in restoreInputs)
        {
            restore();
        }
        foreach (var input in inputs)
        {
            if (!player.Inventory!.Items.Contains(input)
                && !await player.Inventory.AddItemAsync(input.ItemSlot, input).ConfigureAwait(false))
            {
                throw new InvalidOperationException("Could not return an input jewel to its original slot.");
            }
        }

        if (!player.TryAddMoney(fee))
        {
            throw new InvalidOperationException("Could not refund the jewel conversion fee.");
        }
    }

    private static int GetCombineFee(byte stackSize) => (stackSize / 10) * CombineFeePerTen;

    private bool IsCorrectNpcOpened(Player player)
    {
        if (!player.IsAlive
            || player.PlayerState.CurrentState != PlayerState.NpcDialogOpened
            || player.OpenedNpc is not { Definition.NpcWindow: NpcWindow.Lahap } npc
            || player.CurrentMap is not { } map
            || (npc.CurrentMap is not null && (npc.CurrentMap != map || !player.IsInRange(npc.Position, Math.Max(8, player.InfoRange)))))
        {
            player.Logger.LogWarning(
                "Probably Hacker tried to Combine/Dismantle Jewels without talking to Lahap. Dupe Method. Acc: [{accountName}] Character: [{characterName}]", player.Account?.LoginName, player.SelectedCharacter?.Name);
            return false;
        }

        return true;
    }

    private JewelMix? GetJewelMix(byte mixId, Player player)
    {
        var mix = player.GameContext.Configuration.JewelMixes.FirstOrDefault(m => m.Number == mixId);
        if (mix is null)
        {
            player.Logger.LogWarning(
                "Unknown mix type [{mixType}], Player Name: [{characterName}], Account Name: [{accountName}]", mixId,
                player.SelectedCharacter?.Name, player.Account?.LoginName);
        }

        return mix;
    }
}
