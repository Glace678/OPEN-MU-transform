// <copyright file="ClassicEquipmentPriceRules.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Calculate definition, accessory and equipment fallback prices.
// Entry: Calculate and CalculatePotionPrice.
// Collaborators: ItemPriceCalculator and ItemOptionSummary.
// Invariant: Each division, floating-point conversion and option multiplier uses the original order.
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Calculate definition, accessory and equipment fallback prices.</summary>
internal static class ClassicEquipmentPriceRules
{
    private const short ForceWaveSkillId = 66;
    private const short ExplosionSkillId = 223;
    private const short RequiemSkillId = 224;
    private const short PollutionSkillId = 225;

    /// <summary>Calculates the legacy definition, accessory or equipment amount.</summary>
    /// <param name="item">The item.</param>
    /// <param name="definition">The item definition.</param>
    /// <param name="dropLevel">The effective drop level.</param>
    /// <param name="options">The collected price options.</param>
    /// <returns>The evaluated result for the supplied input.</returns>
    internal static long Calculate(Item item, ItemDefinition definition, long dropLevel, ItemOptionSummary options)
    {
        if (definition.Value > 0)
        {
            return GetDefinitionPrice(definition);
        }

        if (UsesAccessoryPrice(definition))
        {
            return CalculateAccessoryPrice(dropLevel, options.FirstRegular);
        }

        var price = CalculateEquipmentBase(item, definition, dropLevel);
        if (options.HasLuck)
        {
            price += price * 25 / 100;
        }

        return ApplyEquipmentOptions(price, options);
    }

    /// <summary>Calculates the potion amount before applying transaction tax.</summary>
    /// <param name="item">The potion stack.</param>
    /// <param name="definition">The potion definition.</param>
    /// <returns>The evaluated result for the supplied input.</returns>
    internal static long CalculatePotionPrice(Item item, ItemDefinition definition)
    {
        var price = GetDefinitionPrice(definition);
        if (item.Level > 0)
        {
            price *= (long)Math.Pow(2, item.Level);
        }

        price = price / 10 * 10;
        return price * item.Durability();
    }

    private static long GetDefinitionPrice(ItemDefinition definition)
        => (long)definition.Value * definition.Value * 10 / 12;

    private static long CalculateEquipmentBase(Item item, ItemDefinition definition, long dropLevel)
    {
        dropLevel += item.Level switch
        {
            5 => 4,
            6 => 10,
            7 => 25,
            8 => 45,
            9 => 65,
            10 => 95,
            11 => 135,
            12 => 185,
            13 => 245,
            14 => 305,
            15 => 365,
            _ => 0,
        };
        var price = item.IsWing()
            ? ((dropLevel + 40) * dropLevel * dropLevel * 11) + 40000000
            : ((dropLevel + 40) * dropLevel * dropLevel / 8) + 100;
        if ((definition.Group < 6 && definition.Width < 2) || definition.Group == 6)
        {
            price = price * 80 / 100;
        }

        if (item.HasSkill && definition.Skill?.Number is not
            (ForceWaveSkillId or ExplosionSkillId or RequiemSkillId or PollutionSkillId))
        {
            price += (long)(price * 1.5);
        }

        return price;
    }

    private static long ApplyEquipmentOptions(long price, ItemOptionSummary options)
    {
        var optionLevel = options.FirstRegular?.Level ?? 0;
        switch (optionLevel)
        {
            case 0:
                break;
            case 1:
                price += (long)(price * 0.6);
                break;
            default:
                price += (long)(price * 0.7 * Math.Pow(2, optionLevel - 1));
                break;
        }

        for (var i = 0; i < options.WingCount; i++)
        {
            price += (long)(price * 0.25);
        }

        for (var i = 0; i < options.ExcellentCount; i++)
        {
            price += price;
        }

        return price;
    }

    private static bool UsesAccessoryPrice(ItemDefinition definition)
        => (definition.Group == 12
            && ((definition.Number > 6 && definition.Number < 36)
                || (definition.Number > 43 && definition.Number != 50)))
            || definition.Group is 13 or 15;

    private static long CalculateAccessoryPrice(long dropLevel, ItemOptionLink? regular)
    {
        var price = (dropLevel * dropLevel * dropLevel) + 100;
        if (regular?.ItemOption?.PowerUpDefinition?.TargetAttribute == Stats.HealthRecoveryMultiplier)
        {
            // Physical damage on a cape did not increase the classic price.
            price += price * regular.Level;
        }

        return price;
    }
}
