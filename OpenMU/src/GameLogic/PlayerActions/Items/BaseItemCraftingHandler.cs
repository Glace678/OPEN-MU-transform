// <copyright file="BaseItemCraftingHandler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Items;

using MUnique.OpenMU.DataModel.Configuration.ItemCrafting;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.GameLogic.Views.NPC;

/// <summary>
/// An abstract item crafting handler which can be overwritten to handle specific crafting requirements.
/// </summary>
public abstract class BaseItemCraftingHandler : IItemCraftingHandler
{
    private readonly CastleSiegeTaxProvider _castleSiegeTaxProvider = new();

    /// <summary>
    /// Gets the randomizer used for crafting success checks.
    /// </summary>
    internal IRandomizer Randomizer { get; init; } = Rand.GetRandomizer();

    /// <summary>
    /// Gets a value indicating whether this handler executes batch crafting where consumption
    /// is capped by minimum amount per batch.
    /// </summary>
    protected virtual bool IsBatchCrafting => false;

    /// <summary>
    /// Gets a value indicating whether an empty result list from
    /// <see cref="CreateOrModifyResultItemsAsync"/> represents a committed crafting failure
    /// rather than an uncommitted recipe error.
    /// </summary>
    protected virtual bool AllowEmptyResultAsFailure => false;

    /// <inheritdoc/>
    public ValueTask<(CraftingResult Result, Item? Item)> DoMixAsync(Player player, byte socketSlot)
        => player.RunPersistenceExclusiveAsync(() => this.MixLockedAsync(player, socketSlot));

    private async ValueTask<(CraftingResult, Item?)> MixLockedAsync(Player player, byte socketSlot)
    {
        if (player.TemporaryStorage is null)
        {
            return (CraftingResult.Failed, null);
        }

        if (this.TryGetRequiredItems(player, out var items, out var successRate) is { } error)
        {
            return (error, null);
        }

        if (this.ValidateSocketSlot(player, items, socketSlot) is { } socketError)
        {
            return (socketError, null);
        }

        var configuration = player.GameContext.Configuration;
        if (SoloBalance.IsEnabled(configuration))
        {
            successRate = 100;
        }

        var inputPrice = this.GetPrice(successRate, items);
        var price = SoloTides.IsEnabled(configuration)
            ? SoloTidesContentEconomy.CraftFee(inputPrice)
            : (int)SoloBalance.ScalePrice(inputPrice, configuration);
        var rollback = new CraftRollback(player, items.SelectMany(r => r.Items));
        if (!await this._castleSiegeTaxProvider.TryPayChaosCostAsync(player, price).ConfigureAwait(false))
        {
            return (CraftingResult.NotEnoughMoney, null);
        }

        using var allocations = rollback.ObserveAllocations();
        rollback.RecordFee(price);
        var committed = false;
        try
        {
            var success = this.Randomizer.NextRandomBool(successRate);
            var outcome = await this.ApplyRecipeAsync(player, items, socketSlot, successRate, success, rollback)
                .ConfigureAwait(false);
            if (!outcome.Valid || !await player.SaveProgressAsync().ConfigureAwait(false))
            {
                return (CraftingResult.Failed, null);
            }

            committed = true;
            player.BackupInventory = null;
            return outcome.Succeeded
                ? (CraftingResult.Success, outcome.OutputItem)
                : (CraftingResult.Failed, null);
        }
        catch (Exception errorDuringMix)
        {
            player.Logger.LogError(errorDuringMix, "Craft failed before settlement.");
            return (CraftingResult.Failed, null);
        }
        finally
        {
            if (!committed)
            {
                await rollback.RestoreAsync(this._castleSiegeTaxProvider).ConfigureAwait(false);
            }
        }
    }

    private async ValueTask<RecipeOutcome> ApplyRecipeAsync(Player player, IList<CraftingRequiredItemLink> inputs,
        byte slot, byte rate, bool success, CraftRollback rollback)
    {
        List<Item> results = [];
        var effectiveSuccess = success;
        if (success)
        {
            results = await this.CreateOrModifyResultItemsAsync(inputs, player, slot, rate).ConfigureAwait(false);
            if (results is not { Count: > 0 })
            {
                if (!this.AllowEmptyResultAsFailure)
                {
                    return new RecipeOutcome(false, false, null);
                }

                effectiveSuccess = false;
            }
            else
            {
                rollback.RecordOutputs(results);
            }
        }

        var batches = this.GetBatchCount(inputs);
        foreach (var input in inputs)
        {
            await this.RequiredItemChangeAsync(player, input, effectiveSuccess, batches, rollback)
                .ConfigureAwait(false);
        }

        await rollback.PlaceOutputsAsync().ConfigureAwait(false);
        return new RecipeOutcome(true, effectiveSuccess, results.LastOrDefault());
    }

    private readonly record struct RecipeOutcome(bool Valid, bool Succeeded, Item? OutputItem);

    /// <summary>Tracks allocations even if a custom recipe throws before returning its outputs.</summary>
    protected static T CreateMixEntity<T>(Player player)
        where T : class => CraftRollback.Create<T>(player);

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
    /// Gets the number of crafting batches which the given materials produce. Handlers which support
    /// stacking materials override this so that validation, price, output and consumption all use the
    /// same unit of measurement.
    /// </summary>
    /// <param name="requiredItems">The linked required items.</param>
    /// <returns>The number of batches.</returns>
    protected virtual int GetBatchCount(IList<CraftingRequiredItemLink> requiredItems) => 1;

    private async ValueTask RequiredItemChangeAsync(Player player, CraftingRequiredItemLink itemLink,
        bool success, int batchCount, CraftRollback rollback)
    {
        var mixResult = success ? itemLink.ItemRequirement.SuccessResult : itemLink.ItemRequirement.FailResult;

        switch (mixResult)
        {
            case MixResult.Disappear:
                await this.ConsumeAsync(player, itemLink, batchCount, rollback).ConfigureAwait(false);
                break;
            case MixResult.ChaosWeaponAndFirstWingsDowngradedRandom:
                itemLink.Items.ForEach(item => DowngradeWeapon(player, item));

                break;
            case MixResult.ThirdWingsDowngradedRandom:
                itemLink.Items.ForEach(item => DowngradeWings(player, item));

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

    private async ValueTask ConsumeAsync(Player player, CraftingRequiredItemLink itemLink, int batchCount,
        CraftRollback rollback)
    {
        var point = player.GameContext.PlugInManager.GetPlugInPoint<IItemDestroyedPlugIn>();

        // Cap consumption only for batch recipes or fixed exact-count requirements without
        // per-item rate bonuses; variable-amount and boost requirements consume all linked items.
        var requirement = itemLink.ItemRequirement;
        var hasCappedAmount = (this.IsBatchCrafting && requirement.MinimumAmount > 0)
            || (requirement.MinimumAmount > 0
                && requirement.MaximumAmount == requirement.MinimumAmount
                && requirement.AddPercentage == 0);
        var remainingToConsume = hasCappedAmount
            ? (long)requirement.MinimumAmount * Math.Max(1, batchCount)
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
            if (item.GetId() != Guid.Empty)
            {
                rollback.RecordDeletion(item);
                if (!await player.PersistenceContext.DeleteAsync(item).ConfigureAwait(false))
                {
                    throw new InvalidOperationException("Could not delete the consumed material.");
                }
            }

            point?.ItemDestroyed(item);
        }
    }

    private static void DowngradeWeapon(Player player, Item item)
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
    }

    private static void DowngradeWings(Player player, Item item)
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
    }
}
