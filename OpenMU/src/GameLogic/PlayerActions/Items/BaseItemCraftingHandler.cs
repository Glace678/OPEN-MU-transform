// <copyright file="BaseItemCraftingHandler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Items;

using MUnique.OpenMU.DataModel.Configuration.ItemCrafting;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.NPC;

/// <summary>
/// An abstract item crafting handler which can be overwritten to handle specific crafting requirements.
/// </summary>
public abstract class BaseItemCraftingHandler : IItemCraftingHandler
{
    private readonly CastleSiegeTaxProvider _castleSiegeTaxProvider = new();

    /// <inheritdoc/>
    public async ValueTask<(CraftingResult Result, Item? Item)> DoMixAsync(Player player, byte socketSlot)
    {
        using var loggerScope = player.Logger.BeginScope(this.GetType());
        if (player.TemporaryStorage is null)
        {
            return (CraftingResult.Failed, null);
        }

        if (this.TryGetRequiredItems(player, out var items, out var successRate) is { } error)
        {
            return (error, null);
        }

        // Validate socket-specific parameters BEFORE charging or destroying any items,
        // so an invalid client-supplied socketSlot never costs the player zen or materials.
        if (this.ValidateSocketSlot(player, items, socketSlot) is { } socketError)
        {
            return (socketError, null);
        }

        if (SoloBalance.IsEnabled(player.GameContext.Configuration))
        {
            successRate = 100;
        }

        player.Logger.LogInformation("Crafting success chance: {successRate} %", successRate);

        var configuration = player.GameContext.Configuration;
        var inputPrice = this.GetPrice(successRate, items);
        var price = SoloTides.IsEnabled(configuration)
            ? SoloTidesContentEconomy.CraftFee(inputPrice)
            : (int)SoloBalance.ScalePrice(inputPrice, configuration);
        if (!await this._castleSiegeTaxProvider.TryPayChaosCostAsync(player, price).ConfigureAwait(false))
        {
            return (CraftingResult.NotEnoughMoney, null);
        }

        await player.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync()).ConfigureAwait(false);

        var success = Rand.NextRandomBool(successRate);
        if (success)
        {
            player.Logger.LogInformation("Crafting succeeded with success chance: {successRate} %", successRate);
            try
            {
                if (await this.DoTheMixAsync(items, player, socketSlot, successRate).ConfigureAwait(false) is { } item)
                {
                    // A4-H1: disable the pre-craft inventory restore as the very first step after the mix
                    // has committed (product created + materials consumed in DoTheMixAsync). This closes the
                    // disconnect window where the product was already built but BackupInventory was not yet
                    // cleared, so a reconnect could fall back to the stale backup and resurrect the consumed
                    // materials. Newly created items are tracked in the temporary storage, not the backup.
                    player.BackupInventory = null;

                    player.Logger.LogInformation("Crafted item: {item}", item);

                    return (CraftingResult.Success, item);
                }
            }
            catch (Exception ex)
            {
                // The mix threw after zen was paid but (because of the reordered DoTheMixAsync)
                // before any input item was destroyed. Refund the zen so the player suffers no net loss.
                player.Logger.LogError(ex, "Crafting mix threw an exception. Refunding the price to prevent asset loss.");
                player.TryAddMoney(price);
                await player.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync()).ConfigureAwait(false);
                return (CraftingResult.Failed, null);
            }

            // DoTheMixAsync returned no item: CreateOrModify produced an empty result.
            // Items were not destroyed (guarded in DoTheMixAsync), but zen was already
            // paid. Refund it so the player has zero net loss.
            player.Logger.LogInformation("Crafting handler produced no result. Refunding the price.");
            player.TryAddMoney(price);
            await player.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync()).ConfigureAwait(false);
            return (CraftingResult.Failed, null);
        }

        player.Logger.LogInformation("Crafting failed with success chance: {successRate} %", successRate);

        // Reset backup inventory to avoid items are restored after failure and sudden disconnect of the client.
        player.BackupInventory = null;
        var batchCount = this.GetBatchCount(items);
        foreach (var i in items)
        {
            await this.RequiredItemChangeAsync(player, i, false, batchCount).ConfigureAwait(false);
        }

        return (CraftingResult.Failed, null);
    }

    /// <inheritdoc/>
    public abstract CraftingResult? TryGetRequiredItems(Player player, out IList<CraftingRequiredItemLink> items,
        out byte successRateByItems);

    /// <summary>
    /// Validates socket-specific parameters (e.g. client-supplied socketSlot) BEFORE
    /// any price is charged or any item is consumed. Override in subclasses that use
    /// the socketSlot parameter. Default implementation accepts any socketSlot.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="requiredItems">The validated required items.</param>
    /// <param name="socketSlot">The client-supplied socket slot.</param>
    /// <returns>An error result if the socketSlot is invalid; otherwise <c>null</c>.</returns>
    protected virtual CraftingResult? ValidateSocketSlot(Player player, IList<CraftingRequiredItemLink> requiredItems, byte socketSlot)
    {
        return null;
    }

    /// <summary>
    /// Gets the price based on the success rate and the required items.
    /// </summary>
    /// <param name="successRate">The success rate.</param>
    /// <param name="requiredItems">The required items.</param>
    /// <returns>The calculated price of the crafting.</returns>
    protected abstract int GetPrice(byte successRate, IList<CraftingRequiredItemLink> requiredItems);

    /// <summary>
    /// Creates the result items or modifies referenced required items as a result.
    /// </summary>
    /// <param name="requiredItems">The required items.</param>
    /// <param name="player">The player.</param>
    /// <param name="socketSlot">The slot of the socket.</param>
    /// <param name="successRate">The success rate of the combination.</param>
    /// <returns>The created or modified items.</returns>
    protected abstract ValueTask<List<Item>> CreateOrModifyResultItemsAsync(
        IList<CraftingRequiredItemLink> requiredItems, Player player, byte socketSlot, byte successRate);

    /// <summary>
    /// Performs the crafting with the specified items.
    /// </summary>
    /// <param name="requiredItems">The required items.</param>
    /// <param name="player">The player.</param>
    /// <param name="socketSlot">The slot of the socket.</param>
    /// <param name="successRate">The success rate of the combination.</param>
    /// <returns>
    /// The created or modified item. If there are multiple, only the last one is returned.
    /// </returns>
    private async ValueTask<Item?> DoTheMixAsync(IList<CraftingRequiredItemLink> requiredItems, Player player,
        byte socketSlot, byte successRate)
    {
        var inputItemSet = requiredItems.SelectMany(r => r.Items).ToHashSet(ReferenceEqualityComparer.Instance);

        // Create or modify the result FIRST, before destroying any input items.
        // If CreateOrModify throws (e.g. invalid socketSlot), the input items are
        // still intact and the caller can refund the price. This prevents the
        // charge-destroy-throw sequence that caused net asset loss.
        var resultItems = await this.CreateOrModifyResultItemsAsync(requiredItems, player, socketSlot, successRate).ConfigureAwait(false);

        // If CreateOrModify produced no result (empty list or null), do NOT destroy
        // any input items. The caller (DoMixAsync) will refund the price so the player
        // suffers no net loss. This closes the empty-list corner case where the old
        // code would still consume materials and keep the zen despite producing nothing.
        if (resultItems is null || resultItems.Count == 0)
        {
            return null;
        }

        try
        {
            var batchCount = this.GetBatchCount(requiredItems);
            foreach (var requiredItemLink in requiredItems)
            {
                await this.RequiredItemChangeAsync(player, requiredItemLink, true, batchCount).ConfigureAwait(false);
            }

            if (player.TemporaryStorage is { } temporaryStorage)
            {
                foreach (var createdItem in resultItems)
                {
                    if (!inputItemSet.Contains(createdItem)
                        && !temporaryStorage.Items.Contains(createdItem))
                    {
                        if (!await temporaryStorage.AddItemAsync(createdItem).ConfigureAwait(false))
                        {
                            throw new InvalidOperationException($"Failed to place crafted item {createdItem} into temporary storage.");
                        }
                    }
                }
            }
        }
        catch
        {
            if (player.TemporaryStorage is { } temporaryStorage)
            {
                foreach (var createdItem in resultItems)
                {
                    if (!inputItemSet.Contains(createdItem))
                    {
                        await temporaryStorage.RemoveItemAsync(createdItem).ConfigureAwait(false);
                        await player.PersistenceContext.DeleteAsync(createdItem).ConfigureAwait(false);
                    }
                }
            }

            throw;
        }

        return resultItems.LastOrDefault();
    }

    /// <summary>
    /// Changes the <see cref="CraftingRequiredItemLink.Items"/> depending on the success.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="itemLink">The item link.</param>
    /// <param name="success"><c>true</c>, if the crafting was successful; Otherwise, <c>false</c>.</param>
    /// <summary>
    /// Gets the number of crafting batches which the given materials produce. Handlers which support
    /// stacking materials override this so that validation, price, output and consumption all use the
    /// same unit of measurement.
    /// </summary>
    /// <param name="requiredItems">The linked required items.</param>
    /// <returns>The number of batches.</returns>
    protected virtual int GetBatchCount(IList<CraftingRequiredItemLink> requiredItems) => 1;

    private async ValueTask RequiredItemChangeAsync(Player player, CraftingRequiredItemLink itemLink, bool success, int batchCount)
    {
        var mixResult = success ? itemLink.ItemRequirement.SuccessResult : itemLink.ItemRequirement.FailResult;

        switch (mixResult)
        {
            case MixResult.Disappear:
                var point = player.GameContext.PlugInManager.GetPlugInPoint<IItemDestroyedPlugIn>();

                // Consume exactly what the material plan promises: the minimum amount per batch, once
                // for every produced batch. Without a minimum amount the requirement means "all given
                // items", which keeps the previous behaviour for such recipes.
                var hasDefinedAmount = itemLink.ItemRequirement.MinimumAmount > 0;
                var remainingToConsume = hasDefinedAmount
                    ? (long)itemLink.ItemRequirement.MinimumAmount * Math.Max(1, batchCount)
                    : long.MaxValue;
                foreach (var item in itemLink.Items.ToList())
                {
                    if (remainingToConsume <= 0)
                    {
                        break;
                    }

                    if (item.IsStackable() && item.Durability > remainingToConsume)
                    {
                        item.Durability -= (byte)remainingToConsume;
                        remainingToConsume = 0;
                        await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(
                            p => p.ItemDurabilityChangedAsync(item, false)).ConfigureAwait(false);
                        break;
                    }

                    remainingToConsume -= item.IsStackable() ? Math.Max(1, (int)item.Durability) : 1;

                    player.Logger.LogDebug("Item {0} is getting destroyed.", item);
                    await player.TemporaryStorage!.RemoveItemAsync(item).ConfigureAwait(false);
                    await player.PersistenceContext.DeleteAsync(item).ConfigureAwait(false);
                    point?.ItemDestroyed(item);
                }

                break;
            case MixResult.ChaosWeaponAndFirstWingsDowngradedRandom:
                itemLink.Items.ForEach(item =>
                {
                    var previousLevel = item.Level;
                    var hadSkill = item.HasSkill;
                    var optionLowered = false;
                    var previousMaxDurability = item.GetMaximumDurabilityOfOnePiece();

                    item.Level = (byte)Rand.NextInt(0, previousLevel);
                    if (item.HasSkill && !item.IsExcellent() && Rand.NextRandomBool())
                    {
                        item.HasSkill = false;
                    }

                    if (item.ItemOptions.FirstOrDefault(
                        o => o.ItemOption?.OptionType == ItemOptionTypes.Option) is { } optionLink
                        && Rand.NextRandomBool())
                    {
                        optionLowered = true;
                        if (optionLink.Level > 1)
                        {
                            optionLink.Level--;
                        }
                        else
                        {
                            item.ItemOptions.Remove(optionLink);
                        }
                    }

                    item.Durability = item.GetMaximumDurabilityOfOnePiece() * item.Durability / previousMaxDurability;
                    player.Logger.LogDebug(
                        "Item {0} was downgraded from level {1} to {2}. Skill removed: {3}. Item option lowered by 1 level: {4}.",
                        item,
                        previousLevel,
                        item.Level,
                        hadSkill && !item.HasSkill,
                        optionLowered);
                });

                break;
            case MixResult.ThirdWingsDowngradedRandom:
                itemLink.Items.ForEach(item =>
                {
                    var previousLevel = item.Level;
                    var downgrade = Rand.NextRandomBool() ? 2 : 3;
                    item.Level = (byte)Math.Max(0, item.Level - downgrade);
                    if (item.ItemOptions.FirstOrDefault(o => o.ItemOption?.OptionType == ItemOptionTypes.Option) is { } optionLink)
                    {
                        item.ItemOptions.Remove(optionLink);
                    }

                    item.Durability = item.GetMaximumDurabilityOfOnePiece();
                    player.Logger.LogDebug("Item {0} was downgraded from level {1} to {2}. Item option was removed.",
                        item, previousLevel, item.Level);
                });

                break;
            default:
                if (player.Logger.IsEnabled(LogLevel.Debug))
                {
                    itemLink.Items.ForEach(item => player.Logger.LogDebug("Item {0} stays as-is.", item));
                }

                // The item stays as is.
                break;
        }
    }
}
