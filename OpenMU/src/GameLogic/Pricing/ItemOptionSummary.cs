// <copyright file="ItemOptionSummary.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Snapshot the facts consumed by the classic price rules.
// Entry: Read.
// Collaborators: ItemPriceCalculator and ItemOptionLink.
// Invariant: Record the first regular option even when its level is zero.
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Items;
using BasicItem = MUnique.OpenMU.Persistence.BasicModel.Item;

/// <summary>Snapshot the facts consumed by the classic price rules.</summary>
internal struct ItemOptionSummary
{
    /// <summary>Gets the number of regular options for the Dinorant price rule.</summary>
    internal int RegularCount { get; private set; }

    /// <summary>Gets the number of excellent option links, not the number of types.</summary>
    internal int ExcellentCount { get; private set; }

    /// <summary>Gets the number of compounding wing options.</summary>
    internal int WingCount { get; private set; }

    /// <summary>Gets a value indicating whether the item has any luck option.</summary>
    internal bool HasLuck { get; private set; }

    /// <summary>Gets a value indicating whether the item has a Guardian option.</summary>
    internal bool HasGuardian { get; private set; }

    /// <summary>Gets the first ordinary item option, if any.</summary>
    internal ItemOptionLink? FirstRegular { get; private set; }

    /// <summary>Reads an item's price options without wrapping the plain persistence list.</summary>
    /// <param name="item">The item currently being valued.</param>
    /// <returns>The price option summary in original list order.</returns>
    internal static ItemOptionSummary Read(Item item)
    {
        if (GetPlainOptions(item) is not { } plainOptions)
        {
            return Read(item.ItemOptions);
        }

        ItemOptionSummary summary = default;
        for (var index = 0; index < plainOptions.Count; index++)
        {
            summary.Add(plainOptions[index]);
        }

        return summary;
    }

    /// <summary>Gets the underlying option list of the exact built-in plain persistence item.</summary>
    /// <param name="item">The owning item.</param>
    /// <returns>The ordered options, or null if a virtual adapter must be respected.</returns>
    internal static IReadOnlyList<ItemOptionLink>? GetPlainOptions(Item item)
        => item.GetType() == typeof(BasicItem)
            ? ((BasicItem)item).RawItemOptions as IReadOnlyList<ItemOptionLink>
            : null;

    /// <summary>Reads the price options in their original enumeration order.</summary>
    /// <param name="options">The option links currently attached to the item.</param>
    /// <returns>The evaluated result for the supplied input.</returns>
    internal static ItemOptionSummary Read(ICollection<ItemOptionLink> options)
    {
        ItemOptionSummary summary = default;
        if (options is IList<ItemOptionLink> indexed)
        {
            for (var index = 0; index < indexed.Count; ++index)
            {
                summary.Add(indexed[index]);
            }

            return summary;
        }

        if (options is HashSet<ItemOptionLink> set)
        {
            foreach (var option in set)
            {
                summary.Add(option);
            }

            return summary;
        }

        foreach (var option in options)
        {
            summary.Add(option);
        }

        return summary;
    }

    private void Add(ItemOptionLink link)
    {
        var type = link.ItemOption?.OptionType;
        if (type == ItemOptionTypes.Option)
        {
            this.RegularCount++;
            this.FirstRegular ??= link;
        }
        else if (type == ItemOptionTypes.Excellent)
        {
            this.ExcellentCount++;
        }
        else if (type == ItemOptionTypes.Wing)
        {
            this.WingCount++;
        }
        else if (type == ItemOptionTypes.Luck)
        {
            this.HasLuck = true;
        }
        else if (type == ItemOptionTypes.GuardianOption)
        {
            this.HasGuardian = true;
        }
    }
}
