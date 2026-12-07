// <copyright file="DefaultDropGenerator.Options.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Apply ordinary, excellent and ancient rolls from immutable descriptors.
// Entry: Item generation.
// Collaborators: DropOptionCatalog and IRandomizer.
// Invariant: Keep legacy selection counts, equality, ordering and forced first draw.
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Apply ordinary, excellent and ancient rolls from immutable descriptors.</summary>
public partial class DefaultDropGenerator
{
    private static bool HasOption(ICollection<ItemOptionLink> links, IncreasableItemOption option, bool compareByValue)
    {
        if (links is IList<ItemOptionLink> indexed)
        {
            for (var i = 0; i < indexed.Count; i++)
            {
                if (Matches(indexed[i], option, compareByValue))
                {
                    return true;
                }
            }

            return false;
        }

        foreach (var link in links)
        {
            if (Matches(link, option, compareByValue))
            {
                return true;
            }
        }

        return false;
    }

    private static bool Matches(ItemOptionLink link, IncreasableItemOption option, bool compareByValue)
        => compareByValue ? object.Equals(link.ItemOption, option) : link.ItemOption == option;

    private void ApplyOption(Item item, DropOptionCatalog.OptionGroup options)
    {
        var rules = options.Definition;
        for (var index = 0; index < rules.MaximumOptionsPerItem; index++)
        {
            if (!this._randomizer.NextRandomBool(rules.AddChance))
            {
                continue;
            }

            var chosen = this.DrawUnusedOption(item, options.Choices, compareByValue: false);
            if (chosen is null)
            {
                break;
            }

            var levels = chosen.Levels;
            item.ItemOptions.Add(new ItemOptionLink
            {
                ItemOption = chosen.Option,
                Level = levels[this._randomizer.NextInt(0, levels.Length)],
            });
        }
    }

    private void AddRandomExcOptions(Item item)
    {
        var catalog = this._catalog.GetOptions(item.Definition!);
        if (catalog.Excellent is not { } options)
        {
            return;
        }

        var rules = options.Definition;
        var existing = ItemOptionSummary.Read(item.ItemOptions).ExcellentCount;
        for (var index = existing; index < rules.MaximumOptionsPerItem; index++)
        {
            // The first excellent option is forced. Later attempts draw their chance even if exhausted.
            if (index != 0 && !this._randomizer.NextRandomBool(rules.AddChance))
            {
                continue;
            }

            var chosen = this.DrawUnusedOption(item, options.Choices, compareByValue: true);
            if (chosen is null)
            {
                break;
            }

            item.ItemOptions.Add(new ItemOptionLink { ItemOption = chosen.Option });
        }
    }

    private void ApplyRandomAncientOption(Item item)
    {
        if (item.Definition is not { } definition)
        {
            return;
        }

        var choices = this._catalog.GetOptions(definition).Ancient;
        if (choices.Length == 0)
        {
            return;
        }

        var selected = choices[this._randomizer.NextInt(0, choices.Length)];
        if (selected.Membership is not { } membership)
        {
            return;
        }

        item.ItemSetGroups.Add(membership);
        if (selected.Bonus is { } option)
        {
            item.ItemOptions.Add(new ItemOptionLink
            {
                ItemOption = option,
                Level = selected.Levels[this._randomizer.NextInt(0, selected.Levels.Length)],
            });
        }
    }

    private DropOptionCatalog.OptionChoice? DrawUnusedOption(
        Item item,
        DropOptionCatalog.OptionChoice[] choices,
        bool compareByValue)
    {
        int count = 0;
        foreach (var choice in choices)
        {
            if (!HasOption(item.ItemOptions, choice.Option, compareByValue))
            {
                count++;
            }
        }

        if (count == 0)
        {
            return null;
        }

        var index = this._randomizer.NextInt(0, count);
        foreach (var choice in choices)
        {
            if (!HasOption(item.ItemOptions, choice.Option, compareByValue) && index-- == 0)
            {
                return choice;
            }
        }

        return null;
    }
}
