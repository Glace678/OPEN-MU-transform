// <copyright file="DefaultDropGenerator.Classic.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Resolve guaranteed and weighted monster groups in their original order.
// Entry: Classic paths in GenerateItemDropsAsync.
// Collaborators: Group buffers, monster tables and item creation.
// Invariant: Group order and RNG arguments match the legacy draw.
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Resolve guaranteed and weighted monster groups in their original order.</summary>
public partial class DefaultDropGenerator
{
    private static void PartitionDropGroups(
        ref DropGroupBuffer guaranteed,
        ref DropGroupBuffer chance,
        IEnumerable<DropItemGroup> groups,
        MonsterDefinition? monster = null)
    {
        if (groups is IList<DropItemGroup> indexed)
        {
            for (var index = 0; index < indexed.Count; index++)
            {
                PartitionGroup(indexed[index], monster, ref guaranteed, ref chance);
            }

            return;
        }

        foreach (var group in groups)
        {
            PartitionGroup(group, monster, ref guaranteed, ref chance);
        }
    }

    private static void PartitionGroup(
        DropItemGroup group,
        MonsterDefinition? monster,
        ref DropGroupBuffer guaranteed,
        ref DropGroupBuffer chance)
    {
        if (monster is not null && !IsGroupRelevant(monster, group))
        {
            return;
        }

        if (group.Chance >= 1.0)
        {
            guaranteed.Add(group);
        }
        else
        {
            chance.Add(group);
        }
    }

    private (IList<Item>? Items, uint Money) GenerateDrops(
        MonsterDefinition monster,
        int gainedExperience,
        ReadOnlySpan<DropItemGroup> guaranteed,
        ReadOnlySpan<DropItemGroup> chance)
    {
        uint money = 0;
        List<Item>? items = null;
        var remaining = monster.NumberOfMaximumItemDrops;
        foreach (var group in guaranteed)
        {
            if (remaining <= 0)
            {
                break;
            }

            this.RecordDrop(monster, group, gainedExperience, ref items, ref money);
            remaining--;
        }

        if (remaining <= 0 || chance.IsEmpty)
        {
            return (items, money);
        }

        // Monster chance groups have always used insertion order. Only scripted event rolls sort.
        double totalChance = 0;
        foreach (var group in chance)
        {
            totalChance += group.Chance;
        }

        for (var index = 0; index < remaining; index++)
        {
            if (this.SelectRandomGroup(chance, totalChance) is { } group)
            {
                this.RecordDrop(monster, group, gainedExperience, ref items, ref money);
            }
        }

        return (items, money);
    }

    private void RecordDrop(
        MonsterDefinition monster,
        DropItemGroup group,
        int gainedExperience,
        ref List<Item>? items,
        ref uint money)
    {
        var item = this.GenerateItemDropOrMoney(monster, group, gainedExperience, out var droppedMoney);
        if (item is not null)
        {
            items ??= new List<Item>(monster.NumberOfMaximumItemDrops);
            items.Add(item);
        }

        if (droppedMoney is not null)
        {
            money += droppedMoney.Value;
        }
    }

    private Item? GenerateItemDropOrMoney(
        MonsterDefinition monster,
        DropItemGroup selectedGroup,
        int gainedExperience,
        out uint? droppedMoney)
    {
        droppedMoney = null;

        if (selectedGroup.PossibleItems?.Count > 0)
        {
            return this.GenerateItemFromGroup(monster, selectedGroup);
        }

        var item = this.GenerateSpecialItem(monster, selectedGroup);
        if (item is null && selectedGroup.ItemType == SpecialItemType.Money)
        {
            if (this._balanceV1Enabled)
            {
                var rank = (double)monster[Stats.Level];
                droppedMoney = (uint)Math.Max(1, Math.Round(8.0 + (1.6 * rank) + (0.006 * rank * rank)));
            }
            else
            {
                droppedMoney = (uint)Math.Max(1, Math.Min(uint.MaxValue, (long)gainedExperience + BaseMoneyDrop));
            }
        }

        return item;
    }

    private Item? GenerateItemFromGroup(MonsterDefinition monster, DropItemGroup group)
    {
        if (monster.DropItemGroups?.Contains(group) == true || group.ItemType == SpecialItemType.Ancient)
        {
            return this.GenerateItemDrop(group, group.PossibleItems!);
        }

        var definition = this.DrawFilteredItem(
            group.PossibleItems!,
            (int)monster[Stats.Level],
            group.ItemType == SpecialItemType.Jewel);
        if (definition is null)
        {
            return null;
        }

        var item = this.GenerateRandomItem(definition);
        if (group.ItemType == SpecialItemType.Excellent)
        {
            this.CompleteExcellent(item);
        }

        return this.ApplyGroupLevel(item, group);
    }

    private ItemDefinition? DrawFilteredItem(ICollection<ItemDefinition> definitions, int monsterLevel, bool jewel)
    {
        if (definitions is IList<ItemDefinition> indexed)
        {
            return this.DrawIndexedItem(indexed, monsterLevel, jewel);
        }

        int count = 0;
        foreach (var definition in definitions)
        {
            if (DropCatalogIndex.IsWithinGenericGroupLevel(definition, monsterLevel, jewel))
            {
                count++;
            }
        }

        if (count == 0)
        {
            return null;
        }

        var chosen = this._randomizer.NextInt(0, count);
        foreach (var definition in definitions)
        {
            if (DropCatalogIndex.IsWithinGenericGroupLevel(definition, monsterLevel, jewel) && chosen-- == 0)
            {
                return definition;
            }
        }

        return null;
    }

    private ItemDefinition? DrawIndexedItem(IList<ItemDefinition> definitions, int monsterLevel, bool jewel)
    {
        int count = 0;
        for (var index = 0; index < definitions.Count; index++)
        {
            if (DropCatalogIndex.IsWithinGenericGroupLevel(definitions[index], monsterLevel, jewel))
            {
                count++;
            }
        }

        if (count == 0)
        {
            return null;
        }

        var chosen = this._randomizer.NextInt(0, count);
        for (var index = 0; index < definitions.Count; index++)
        {
            var definition = definitions[index];
            if (DropCatalogIndex.IsWithinGenericGroupLevel(definition, monsterLevel, jewel) && chosen-- == 0)
            {
                return definition;
            }
        }

        return null;
    }

    private Item? GenerateSpecialItem(MonsterDefinition monster, DropItemGroup selectedGroup)
    {
        return selectedGroup.ItemType switch
        {
            SpecialItemType.Ancient => this.GenerateRandomAncient(),
            SpecialItemType.Excellent => this.GenerateRandomExcellentItem((int)monster[Stats.Level]),
            SpecialItemType.RandomItem => this.GenerateRandomItem((int)monster[Stats.Level], false),
            SpecialItemType.SocketItem => this.GenerateRandomItem((int)monster[Stats.Level], true),
            _ => null,
        };
    }

    private DropItemGroup? SelectRandomGroup(ReadOnlySpan<DropItemGroup> groups, double totalChance)
    {
        var remainingThreshold = this._randomizer.NextDouble();
        if (totalChance > 1.0)
        {
            remainingThreshold *= totalChance;
        }

        // Keep the original random draw for all-zero lists, but never select a zero-weight group.
        foreach (var group in groups)
        {
            if (group.Chance == 0 || remainingThreshold > group.Chance)
            {
                remainingThreshold -= group.Chance;
            }
            else
            {
                return group;
            }
        }

        return null;
    }
}
