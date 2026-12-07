// <copyright file="ItemPriceCalculator.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 计算旧版物品基础价格以及新规则的估价入口。
// ItemPriceCalculator 的买卖价入口
// 接收物品定义和词条；返回 Zen 给交易逻辑。
// 整数运算、乘除及取整顺序影响最终价格。
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>
/// This calculator calculates the item prices.
/// </summary>
/// <remarks>
/// At the moment it looks all pretty hard coded (like at the original server), so maybe in a future version we could
/// write a more generic calculator, which can be influenced by configuration instead of hard-coded item ids.
/// A nice approach would be to have a "rule" for each item definition, about how to calculate the price.
/// </remarks>
public class ItemPriceCalculator
{
    private const long MaximumPrice = 3_000_000_000;
    private const float DestroyedPetPenalty = 2.0f;
    private const float DestroyedItemPenalty = 1.4f;

    /// <summary>
    /// Calculates the selling price of the item for its maximum durability.
    /// </summary>
    /// <param name="item">The item.</param>
    /// <returns>The selling price.</returns>
    public long CalculateSellingPrice(Item item) => this.CalculateSellingPrice(
        item,
        item.GetMaximumDurabilityOfOnePiece());

    /// <summary>Calculates a profile-aware resale valuation.</summary>
    /// <param name="item">The item.</param>
    /// <param name="durability">The current durability.</param>
    /// <param name="configuration">The active game configuration.</param>
    /// <returns>The payable resale price.</returns>
    public long CalculateSellingPrice(Item item, byte durability, GameConfiguration configuration)
        => BalanceV1Economy.TryGetSellingPrice(item, configuration, out var price)
            ? price : this.CalculateSellingPrice(item, durability);

    /// <summary>Calculates a profile-aware full-durability crafting valuation.</summary>
    /// <param name="item">The item.</param>
    /// <param name="configuration">The active game configuration.</param>
    /// <returns>The consistent resale valuation.</returns>
    public long CalculateSellingPrice(Item item, GameConfiguration configuration)
        => this.CalculateSellingPrice(item, item.GetMaximumDurabilityOfOnePiece(), configuration);

    /// <summary>
    /// Calculates the selling price of the item, which the player gets if he is selling an item to a merchant.
    /// It's usually a third of the buying price, minus a durability factor.
    /// </summary>
    /// <param name="item">The item.</param>
    /// <param name="durability">The current durability of the <paramref name="item"/>.</param>
    /// <returns>The selling price.</returns>
    public long CalculateSellingPrice(Item item, byte durability)
    {
        item.ThrowNotInitializedProperty(item.Definition is null, nameof(item.Definition));

        var sellingPrice = CalculateBuyingPrice(item) / 3;
        if (item.Definition.Group == ItemConstants.SiegePotion.Group
            && item.Definition.Number == ItemConstants.SiegePotion.Number)
        {
            // A default mix produces ten potions. Keep the stack resale below its crafting fee.
            const int blessPotionResale = 5000;
            const int soulPotionResale = 2500;
            return Math.Min(sellingPrice, (long)durability * (item.Level == 0 ? blessPotionResale : soulPotionResale));
        }

        if (item.Definition.Group == 14 && item.Definition.Number <= 8)
        {
            // Potions + Antidote
            return sellingPrice;
        }

        if (!item.IsTrainablePet())
        {
            var maxDurability = item.GetMaximumDurabilityOfOnePiece();
            if (maxDurability > 1 && maxDurability > durability)
            {
                float multiplier = 1.0f - ((float)durability / maxDurability);
                long loss = (long)(sellingPrice * 0.6 * multiplier);
                sellingPrice -= loss;
            }
        }

        return RoundPrice(sellingPrice);
    }

    /// <summary>
    /// Calculates the repair price of the item, which the player has to pay if he wants to repair the item.
    /// </summary>
    /// <param name="item">The item.</param>
    /// <param name="npcDiscount">If set to <c>true</c>, the item is repaired through an NPC which gives a discount.</param>
    /// <returns>The repair price.</returns>
    public long CalculateRepairPrice(Item item, bool npcDiscount)
        => this.CalculateRepairPrice(item, npcDiscount, null);

    /// <summary>Calculates a repair price using the active profile's purchase valuation.</summary>
    /// <param name="item">The item.</param>
    /// <param name="npcDiscount">Whether the NPC discount applies.</param>
    /// <param name="configuration">An optional active configuration.</param>
    /// <returns>The repair price.</returns>
    public long CalculateRepairPrice(Item item, bool npcDiscount, GameConfiguration? configuration)
    {
        if (item.GetMaximumDurabilityOfOnePiece() == 0)
        {
            return 0;
        }

        const long maximumBasePrice = 400_000_000;
        var isPet = item.IsTrainablePet();
        var buyingPrice = configuration is null ? this.CalculateFinalBuyingPrice(item) : this.CalculateFinalBuyingPrice(
            item, configuration);
        var basePrice = Math.Min(buyingPrice / (isPet ? 1 : 3), maximumBasePrice);
        basePrice = RoundPrice(basePrice);

        float squareRootOfBasePrice = (float)Math.Sqrt(basePrice);
        float squareRootOfSquareRoot = (float)Math.Sqrt(squareRootOfBasePrice);
        float missingDurability = 1 - ((float)item.Durability() / item.GetMaximumDurabilityOfOnePiece());
        float repairPrice = (3.0f * squareRootOfBasePrice * squareRootOfSquareRoot * missingDurability) + 1.0f;
        if (item.Durability <= 0)
        {
            if (isPet)
            {
                repairPrice *= DestroyedPetPenalty;
            }
            else
            {
                repairPrice *= DestroyedItemPenalty;
            }
        }

        if (!npcDiscount)
        {
            repairPrice *= 2.5f;
        }

        return RoundPrice((long)repairPrice);
    }

    /// <summary>
    /// Calculates the final buying price of the item, which the player has to pay if he wants to buy the item from a merchant.
    /// </summary>
    /// <param name="item">The item.</param>
    /// <returns>The buying price.</returns>
    public long CalculateFinalBuyingPrice(Item item) => RoundPrice(CalculateBuyingPrice(item));

    /// <summary>Calculates a profile-aware final purchase valuation.</summary>
    /// <param name="item">The item.</param>
    /// <param name="configuration">The active configuration.</param>
    /// <returns>The exact reviewed price, or the unchanged legacy price.</returns>
    public long CalculateFinalBuyingPrice(Item item, GameConfiguration configuration)
        => BalanceV1Economy.TryGetBuyingPrice(item, configuration, out var price)
            ? price : this.CalculateFinalBuyingPrice(item);

    /// <summary>Calculates the exact pre-tax charge for an NPC stock entry.</summary>
    /// <param name="item">The actual stock entry, including its whole stack.</param>
    /// <param name="configuration">The active configuration.</param>
    /// <returns>Payable Zen before applying the current shop tax.</returns>
    public long CalculateNpcPurchasePrice(Item item, GameConfiguration configuration)
        => SoloTidesStarterSupplies.TryQuote(item, configuration, true, out var price)
           || SoloTidesEquipmentPrices.TryQuote(item, configuration, true, out price)
            ? price
            : SoloBalance.ScalePrice(this.CalculateFinalBuyingPrice(item, configuration), configuration);

    /// <summary>Gets the actual NPC sell value without changing crafting/equipment valuation.</summary>
    /// <param name="item">The item being sold.</param>
    /// <param name="configuration">The active configuration.</param>
    /// <returns>Zen returned to the wallet.</returns>
    public long CalculateNpcSalePrice(Item item, GameConfiguration configuration)
        => SoloTidesStarterSupplies.TryQuote(item, configuration, false, out var price)
           || SoloTidesEquipmentPrices.TryQuote(item, configuration, false, out price)
            ? price
            : SoloBalance.ScalePrice(this.CalculateSellingPrice(item, item.Durability(), configuration), configuration);

    /// <summary>Gets the actual repair fee, applying the active budget exactly once.</summary>
    /// <param name="item">The item being repaired.</param>
    /// <param name="npcService">Whether the repair comes from a supported NPC.</param>
    /// <param name="configuration">The active configuration.</param>
    /// <returns>Zen charged for the repair.</returns>
    public long CalculateNpcRepairPrice(Item item, bool npcService, GameConfiguration configuration)
        => SoloTidesEquipmentPrices.TryQuoteRepair(item, npcService, configuration, out var price)
            ? price
            : SoloBalance.ScalePrice(this.CalculateRepairPrice(item, npcService, configuration), configuration);

    /// <summary>Calculates a profile-aware legacy crafting valuation.</summary>
    /// <param name="item">The item.</param>
    /// <param name="configuration">The active configuration.</param>
    /// <returns>The reviewed price, or the unchanged legacy crafting valuation.</returns>
    public long CalculateFinalOldBuyingPrice(Item item, GameConfiguration configuration)
        => BalanceV1Economy.TryGetBuyingPrice(item, configuration, out var price)
            ? price : this.CalculateFinalOldBuyingPrice(item);

    /// <summary>
    /// Calculates the final "old" buying price of the item.
    /// Supposedly in earlier versions jewel reference prices were different, and those were used since for Chaos Weapon and First Wings craftings rate calculations.
    /// </summary>
    /// <param name="item">The item.</param>
    /// <returns>The "old" buying price.</returns>
    public long CalculateFinalOldBuyingPrice(Item item)
    {
        var legacyValue = SpecialItemPriceRules.GetLegacyCraftingPrice(item);
        return legacyValue is { } price ? RoundPrice(price) : this.CalculateFinalBuyingPrice(item);
    }

    private static long RoundPrice(long price) => price;

    private static long CalculateBuyingPrice(Item item)
    {
        item.ThrowNotInitializedProperty(item.Definition is null, nameof(item.Definition));

        var definition = item.Definition!;
        if (definition.Value > 0 && definition.Group is 12 or 15)
        {
            return definition.Value;
        }

        if (item.IsTrainablePet())
        {
            return item.IsDarkRaven() ? item.Level * 1_000_000 : item.Level * 2_000_000;
        }

        return CalculateClassicBuyingPrice(item, definition);
    }

    private static long CalculateClassicBuyingPrice(Item item, ItemDefinition definition)
    {
        var options = ItemOptionSummary.Read(item);
        var dropLevel = definition.DropLevel + (item.Level * 3) + (options.ExcellentCount > 0 ? 25 : 0);
        var specialPrice = SpecialItemPriceRules.GetPrice(item, options.RegularCount);
        if (specialPrice is null && definition.Value > 0 && definition.Group == 14 && definition.Number <= 8)
        {
            return ClassicEquipmentPriceRules.CalculatePotionPrice(item, definition);
        }

        var price = specialPrice ?? ClassicEquipmentPriceRules.Calculate(item, definition, dropLevel, options);
        if (options.HasGuardian)
        {
            price += price * 16 / 100;
        }

        return Math.Min(price, MaximumPrice);
    }
}
