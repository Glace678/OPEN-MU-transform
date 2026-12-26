// <copyright file="DefaultDropGenerator.Items.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Generate and decorate concrete item results.
// Entry: Public item methods and monster item rolls.
// Collaborators: DropCatalogIndex and the caller-provided random source.
// Invariant: Item selection precedes skill, options and final durability.
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Generate and decorate concrete item results.</summary>
public partial class DefaultDropGenerator
{
    /// <summary>
    /// Gets a random item.
    /// </summary>
    /// <param name="monsterLevel">The monster level.</param>
    /// <param name="isSocketItem">If set to <c>true</c>, it selects only socket items.</param>
    /// <returns>A random item.</returns>
    protected Item? GenerateRandomItem(int monsterLevel, bool isSocketItem)
    {
        var possible = this.GetPossibleList(monsterLevel, isSocketItem);
        var item = this.GenerateRandomItem(possible);
        if (item is null)
        {
            return null;
        }

        item.Level = GetItemLevelByMonsterLevel(item.Definition!, monsterLevel);
        item.Durability = item.GetMaximumDurabilityOfOnePiece();
        return item;
    }

    /// <summary>
    /// Applies random options to the item.
    /// </summary>
    /// <param name="item">The item.</param>
    protected void ApplyRandomOptions(Item item)
    {
        var definition = item.Definition!;
        foreach (var option in this._catalog.GetOptions(definition).Ordinary)
        {
            this.ApplyOption(item, option);
        }

        if (definition.MaximumSockets > 0)
        {
            item.SocketCount = this._randomizer.NextInt(1, definition.MaximumSockets + 1);
        }

        if (item.CanHaveSkill())
        {
            item.HasSkill = this._randomizer.NextRandomBool(SkillDropChancePercent);
        }
    }

    /// <summary>
    /// Gets a random excellent item.
    /// </summary>
    /// <param name="monsterLevel">The monster level, if it's a monster drop.</param>
    /// <param name="possibleItems">The possible items, if the drop is from an item box (e.g. box of kundun).</param>
    /// <returns>A random excellent item.</returns>
    protected Item? GenerateRandomExcellentItem(int monsterLevel = 0, ICollection<ItemDefinition>? possibleItems = null)
    {
        if (monsterLevel < this._excellentItemDropLevelDelta && possibleItems is null)
        {
            return null;
        }

        var possible = possibleItems ?? this.GetPossibleList(monsterLevel - this._excellentItemDropLevelDelta);
        var item = this.GenerateRandomItem(possible);
        if (item is null)
        {
            return null;
        }

        this.CompleteExcellent(item);
        return item;
    }

    /// <summary>
    /// Gets a random ancient item.
    /// </summary>
    /// <param name="possibleItems">The possible items, if restricted by a drop group.</param>
    /// <returns>A random ancient item.</returns>
    protected Item? GenerateRandomAncient(ICollection<ItemDefinition>? possibleItems = null)
    {
        var item = this.GenerateRandomItem(this.GetAncientCandidates(possibleItems));
        if (item is null)
        {
            return null;
        }

        item.HasSkill = item.CanHaveSkill(); // every ancient item got skill

        this.ApplyRandomAncientOption(item);
        item.Durability = item.GetMaximumDurabilityOfOnePiece();
        return item;
    }

    private static byte GetItemLevelByMonsterLevel(ItemDefinition itemDefinition, int monsterLevel)
    {
        if (monsterLevel <= itemDefinition.DropLevel)
        {
            return 0;
        }

        return (byte)Math.Min((monsterLevel - itemDefinition.DropLevel) / 3, itemDefinition.MaximumItemLevel);
    }

    private Item? GenerateItemDrop(DropItemGroup selectedGroup, ICollection<ItemDefinition>? possibleItems)
    {
        var item = selectedGroup.ItemType switch
        {
            SpecialItemType.Ancient => this.GenerateRandomAncient(
                possibleItems is { Count: > 0 } ? possibleItems : null),
            SpecialItemType.Excellent => this.GenerateRandomExcellentItem(possibleItems: possibleItems),
            _ => this.GenerateRandomItem(possibleItems),
        };

        if (item is null)
        {
            return null;
        }

        return this.ApplyGroupLevel(item, selectedGroup);
    }

    private Item ApplyGroupLevel(Item item, DropItemGroup selectedGroup)
    {
        if (selectedGroup is ItemDropItemGroup itemDropItemGroup)
        {
            int minLevel = Math.Min(itemDropItemGroup.MinimumLevel, itemDropItemGroup.MaximumLevel);
            int maxLevel = Math.Max(itemDropItemGroup.MinimumLevel, itemDropItemGroup.MaximumLevel);
            item.Level = (byte)this._randomizer.NextInt(minLevel, maxLevel + 1);
        }
        else if (selectedGroup.ItemLevel is { } itemLevel)
        {
            item.Level = itemLevel;
        }
        else
        {
            // no level defined, so it stays at 0.
        }

        item.Level = Math.Min(item.Level, item.Definition!.MaximumItemLevel);
        // Grouped rewards are fresh items; initialize durability from their final level and quality.
        item.Durability = item.GetMaximumDurabilityOfOnePiece();

        return item;
    }

    private void CompleteExcellent(Item item)
    {
        item.HasSkill = item.CanHaveSkill();
        this.AddRandomExcOptions(item);
        item.Durability = item.GetMaximumDurabilityOfOnePiece();
    }

    private Item? GenerateRandomItem(ICollection<ItemDefinition>? possibleItems)
    {
        if (possibleItems is null || possibleItems.Count == 0)
        {
            return null;
        }

        return this.GenerateRandomItem(possibleItems.ElementAt(this._randomizer.NextInt(0, possibleItems.Count)));
    }

    private Item GenerateRandomItem(ItemDefinition definition)
    {
        var item = new TemporaryItem { Definition = definition };
        this.ApplyRandomOptions(item);
        return item;
    }

    private ICollection<ItemDefinition> GetAncientCandidates(ICollection<ItemDefinition>? possibleItems)
    {
        if (possibleItems is null)
        {
            return this._catalog.Ancient;
        }

        var candidates = new List<ItemDefinition>(possibleItems.Count);
        foreach (var definition in possibleItems)
        {
            if (definition is not null && this._catalog.GetOptions(definition).Ancient.Length != 0)
            {
                candidates.Add(definition);
            }
        }

        return candidates;
    }

    private ItemDefinition[]? GetPossibleList(int monsterLevel, bool isSocketItem = false)
    {
        var tier = this._catalog.GetTier(monsterLevel);
        return isSocketItem ? tier?.Socket : tier?.Common;
    }
}
