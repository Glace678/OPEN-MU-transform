// <copyright file="FenrirUpgradeCraftingGold.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Craftings;

using MUnique.OpenMU.DataModel.Configuration.ItemCrafting;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.Views.NPC;

/// <summary>
/// A crafting to upgrade a Red Fenrir to a Blue, Black or Golden one.
/// A golden can be crafted by adding only excellent items to the mix.
/// </summary>
public class FenrirUpgradeCraftingGold : BaseItemCraftingHandler
{
    private readonly ItemPriceCalculator _priceCalculator = new();

    /// <inheritdoc/>
    public override CraftingResult? TryGetRequiredItems(Player player, out IList<CraftingRequiredItemLink> items,
        out byte successRateByItems)
    {
        successRateByItems = 0;
        items = new List<CraftingRequiredItemLink>(4);
        var inputItems = player.TemporaryStorage!.Items.ToList();
        var itemsLevelAndOption4gold = inputItems
            .Where(item => item.Level >= 11
                && item.ItemOptions.Any(o => o.ItemOption?.OptionType == ItemOptionTypes.Option)
                && item.IsExcellent())
            .ToList();
        var itemsLevelAndOption4 = inputItems
            .Where(item => (item.Level >= 11
                    && item.ItemOptions.Any(o => o.ItemOption?.OptionType == ItemOptionTypes.Option)
                    && !item.IsExcellent())
                || (item.Level >= 4
                    && item.Level <= 10
                    && item.ItemOptions.Any(o => o.ItemOption?.OptionType == ItemOptionTypes.Option)))
            .ToList();
        var randomWeapons = itemsLevelAndOption4
            .Where(item => item.IsWearable()
                && item.Definition!.BasePowerUpAttributes.Any(a => a.TargetAttribute == Stats.AttackSpeedByWeapon))
            .ToList();

        var randomArmors = itemsLevelAndOption4
           .Where(item => item.IsWearable()
                && item.Definition!.BasePowerUpAttributes.Any(a => a.TargetAttribute == Stats.DefenseBase))
           .ToList();

        var randomWeaponsGold = itemsLevelAndOption4gold
            .Where(item => item.IsWearable()
                && item.Definition!.BasePowerUpAttributes.Any(a => a.TargetAttribute == Stats.AttackSpeedByWeapon))
            .ToList();

        var randomArmorsGold = itemsLevelAndOption4gold
            .Where(item => item.IsWearable()
                && item.Definition!.BasePowerUpAttributes.Any(a => a.TargetAttribute == Stats.DefenseBase))
            .ToList();

        if (randomArmors.Any() && randomWeapons.Any())
        {
            // Either Weapons or Armors, not both
            return CraftingResult.IncorrectMixItems;
        }

        if (randomArmors.Any() && randomWeaponsGold.Any())
        {
            // Either Weapons or Armors, not both
            return CraftingResult.IncorrectMixItems;
        }

        if (randomArmors.Any() && randomArmorsGold.Any())
        {
            // Either Weapons or Armors, not both
            return CraftingResult.IncorrectMixItems;
        }

        if (randomWeapons.Any() && randomWeaponsGold.Any())
        {
            // Either Weapons or Armors, not both
            return CraftingResult.IncorrectMixItems;
        }

        if (randomWeapons.Any() && randomArmorsGold.Any())
        {
            // Either Weapons or Armors, not both
            return CraftingResult.IncorrectMixItems;
        }

        if (randomArmorsGold.Any() && randomWeaponsGold.Any())
        {
            // Either Weapons or Armors, not both
            return CraftingResult.IncorrectMixItems;
        }

        if (!(randomArmors.Any() || randomWeapons.Any() || randomArmorsGold.Any() || randomWeaponsGold.Any()))
        {
            return CraftingResult.LackingMixItems;
        }

        var hornOfFenrir = inputItems.FirstOrDefault(item => item.Definition?.Name.ValueInNeutralLanguage == "Horn of Fenrir");
        var chaosItems = inputItems.Where(item => item.Definition?.Name.ValueInNeutralLanguage == "Jewel of Chaos").ToList();
        var chaosCount = chaosItems.Sum(item => item.IsStackable() ? (int)item.Durability : 1);
        var jewelsOfLife = inputItems.Where(item => item.Definition?.Name.ValueInNeutralLanguage == "Jewel of Life").ToList();
        var jewelsOfLifeCount = jewelsOfLife.Sum(item => item.IsStackable() ? (int)item.Durability : 1);

        if (hornOfFenrir is null
            || chaosCount < 1
            || jewelsOfLifeCount < 5)
        {
            return CraftingResult.LackingMixItems;
        }

        if (hornOfFenrir.ItemOptions.Any(o => o.ItemOption?.OptionType is { } optionType
            && (optionType == ItemOptionTypes.BlackFenrir
                || optionType == ItemOptionTypes.BlueFenrir
                || optionType == ItemOptionTypes.GoldFenrir)))
        {
            return CraftingResult.IncorrectMixItems;
        }

        if (chaosCount > 1 || jewelsOfLifeCount > 5)
        {
            return CraftingResult.TooManyItems;
        }

        inputItems.Remove(hornOfFenrir);
        chaosItems.ForEach(item => inputItems.Remove(item));
        jewelsOfLife.ForEach(item => inputItems.Remove(item));
        randomWeapons.ForEach(item => inputItems.Remove(item));
        randomArmors.ForEach(item => inputItems.Remove(item));
        randomWeaponsGold.ForEach(item => inputItems.Remove(item));
        randomArmorsGold.ForEach(item => inputItems.Remove(item));

        if (inputItems.Any())
        {
            return CraftingResult.TooManyItems;
        }

        items.Add(new CraftingRequiredItemLink(hornOfFenrir.GetAsEnumerable(),
            new TransientItemCraftingRequiredItem { PossibleItems = { hornOfFenrir.Definition! }, MinimumAmount = 1,
            MaximumAmount = 1, Reference = 1, SuccessResult = MixResult.StaysAsIs }));
        items.Add(new CraftingRequiredItemLink(chaosItems, new TransientItemCraftingRequiredItem { PossibleItems =
            { chaosItems.First().Definition! }, MinimumAmount = 1, MaximumAmount = 1 }));
        items.Add(new CraftingRequiredItemLink(jewelsOfLife, new TransientItemCraftingRequiredItem { PossibleItems =
            { jewelsOfLife.First().Definition! }, MinimumAmount = 5, MaximumAmount = 5 }));
        if (randomWeapons.Any())
        {
            items.Add(new CraftingRequiredItemLink(randomWeapons,
                new TransientItemCraftingRequiredItem { MinimumAmount = 1, MaximumAmount = 1, Reference = 2 }));
            successRateByItems = (byte)Math.Min(79, randomWeapons.Sum(
                item => this._priceCalculator.CalculateSellingPrice(item,
                player.GameContext.Configuration)) * 100 / 1_000_000);
        }

        if (randomArmors.Any())
        {
            items.Add(new CraftingRequiredItemLink(randomArmors, new TransientItemCraftingRequiredItem { MinimumAmount =
                1, MaximumAmount = 1, Reference = 3 }));
            successRateByItems = (byte)Math.Min(79, randomArmors.Sum(
                item => this._priceCalculator.CalculateSellingPrice(item,
                player.GameContext.Configuration)) * 100 / 1_000_000);
        }

        if (randomWeaponsGold.Any())
        {
            items.Add(new CraftingRequiredItemLink(randomWeaponsGold,
                new TransientItemCraftingRequiredItem { MinimumAmount = 1, MaximumAmount = 1, Reference = 4 }));
            successRateByItems = (byte)Math.Min(79, randomWeaponsGold.Sum(
                item => this._priceCalculator.CalculateSellingPrice(item,
                player.GameContext.Configuration)) * 100 / 1_000_000);
        }

        if (randomArmorsGold.Any())
        {
            items.Add(new CraftingRequiredItemLink(randomArmorsGold,
                new TransientItemCraftingRequiredItem { MinimumAmount = 1, MaximumAmount = 1, Reference = 4 }));
            successRateByItems = (byte)Math.Min(79, randomArmorsGold.Sum(
                item => this._priceCalculator.CalculateSellingPrice(item,
                player.GameContext.Configuration)) * 100 / 1_000_000);
        }

        return null;
    }

    /// <inheritdoc />
    protected override int GetPrice(byte successRate, IList<CraftingRequiredItemLink> requiredItems)
    {
        return 10_000_000;
    }

    /// <inheritdoc/>
    protected override async ValueTask<List<Item>> CreateOrModifyResultItemsAsync(
        IList<CraftingRequiredItemLink> requiredItems, Player player, byte socketIndex, byte successRate)
    {
        var fenrir = requiredItems.First(i => i.ItemRequirement.Reference == 1).Items.First();
        fenrir.Durability = 255;

        IEnumerable<IncreasableItemOption> fenrirOptions;
        if (requiredItems.Any(i => i.ItemRequirement.Reference == 2))
        {
            fenrirOptions = fenrir.Definition!.PossibleItemOptions.SelectMany(opt =>
                opt.PossibleOptions.Where(o => o.OptionType == ItemOptionTypes.BlackFenrir));
        }
        else if (requiredItems.Any(i => i.ItemRequirement.Reference == 3))
        {
            fenrirOptions = fenrir.Definition!.PossibleItemOptions.SelectMany(opt =>
                opt.PossibleOptions.Where(o => o.OptionType == ItemOptionTypes.BlueFenrir));
        }
        else
        {
            fenrirOptions = fenrir.Definition!.PossibleItemOptions.SelectMany(opt =>
                opt.PossibleOptions.Where(o => o.OptionType == ItemOptionTypes.GoldFenrir));
        }

        foreach (var option in fenrirOptions)
        {
            var optionLink = player.PersistenceContext.CreateNew<ItemOptionLink>();
            optionLink.ItemOption = option;
            fenrir.ItemOptions.Add(optionLink);
        }

        return new List<Item> { fenrir };
    }
}
