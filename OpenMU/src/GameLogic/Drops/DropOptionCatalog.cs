// <copyright file="DropOptionCatalog.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Describe the random option groups and valid level draws for an item.
// Entry: Construction on first use of a linked item definition.
// Collaborators: DropCatalogIndex and DefaultDropGenerator option application.
// Invariant: Preserve first-seen order, duplicate bonus levels and empty ancient draws.
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Items;

/// <summary>Describe the random option groups and valid level draws for an item.</summary>
internal sealed class DropOptionCatalog
{
    /// <summary>Initializes a new instance of the <see cref="DropOptionCatalog"/> class.</summary>
    /// <param name="definition">The item definition.</param>
    /// <param name="maximumOptionLevel">The maximum ordinary option level.</param>
    internal DropOptionCatalog(ItemDefinition definition, byte maximumOptionLevel)
    {
        var ordinary = new List<OptionGroup>();
        foreach (var group in definition.PossibleItemOptions ?? [])
        {
            var containsExcellent = group.PossibleOptions.Any(IsExcellent);
            if (containsExcellent)
            {
                this.Excellent ??= new OptionGroup(
                    group,
                    group.PossibleOptions.Select(static option => new OptionChoice(option, [])).ToArray());
            }
            else if (group.AddsRandomly)
            {
                ordinary.Add(new OptionGroup(group, group.PossibleOptions.Select(option =>
                    new OptionChoice(option, GetOrdinaryLevels(option, maximumOptionLevel))).ToArray()));
            }
        }

        this.Ordinary = ordinary.ToArray();
        this.Ancient = (definition.PossibleItemSetGroups ?? []).Where(IsAncient).Select(set =>
        {
            var membership = set.Items.FirstOrDefault(candidate => object.Equals(candidate.ItemDefinition, definition));
            var bonus = membership?.BonusOption;
            var levels = bonus?.LevelDependentOptions.Select(option => option.Level).DefaultIfEmpty(0).ToArray();
            return new AncientChoice(membership, bonus, levels ?? []);
        }).ToArray();
    }

    /// <summary>Gets the non-excellent random groups in their configuration order.</summary>
    internal OptionGroup[] Ordinary { get; }

    /// <summary>Gets the first group containing an excellent item option.</summary>
    internal OptionGroup? Excellent { get; }

    /// <summary>Gets the ancient draws, including sets without this item membership.</summary>
    internal AncientChoice[] Ancient { get; }

    private static bool IsExcellent(IncreasableItemOption option)
        => object.Equals(option.OptionType, ItemOptionTypes.Excellent);

    private static bool IsAncient(ItemSetGroup group)
        => group.Options?.PossibleOptions.Any(
            static candidate => object.Equals(candidate.OptionType, ItemOptionTypes.AncientOption)) ?? false;

    private static int[] GetOrdinaryLevels(IncreasableItemOption option, byte maximumOptionLevel)
    {
        var levelOptions = option.LevelDependentOptions;
        return levelOptions.Select(value => value.Level)
            .Concat(levelOptions.Count > 0 ? [1] : Array.Empty<int>())
            .Distinct()
            .Where(level => level <= maximumOptionLevel)
            .DefaultIfEmpty(0)
            .ToArray();
    }

    /// <summary>Binds one item option to its ordered permitted level draws.</summary>
    /// <param name="Option">The original option definition.</param>
    /// <param name="Levels">The selectable level values.</param>
    internal sealed record OptionChoice(IncreasableItemOption Option, int[] Levels);

    /// <summary>Binds live option odds to the frozen candidate order.</summary>
    /// <param name="Definition">The configured group.</param>
    /// <param name="Choices">The indexed candidates.</param>
    internal sealed record OptionGroup(ItemOptionDefinition Definition, OptionChoice[] Choices);

    /// <summary>Binds an ancient draw to its optional membership and bonus levels.</summary>
    /// <param name="Membership">The optional set membership.</param>
    /// <param name="Bonus">The optional bonus.</param>
    /// <param name="Levels">The bonus draws.</param>
    internal sealed record AncientChoice(ItemOfItemSet? Membership, IncreasableItemOption? Bonus, int[] Levels);
}
