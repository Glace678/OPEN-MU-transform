// <copyright file="DefaultDropGenerator.BalanceV1.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Resolve content-rank equipment, jewel and quest draws.
// Entry: BalanceV1 monster kills.
// Collaborators: BalanceV1 rules and the item-tier catalog.
// Invariant: Equipment, jewel and quest outcomes consume RNG in that order.
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Resolve content-rank equipment, jewel and quest draws.</summary>
public partial class DefaultDropGenerator
{
    private static void AddJewelGroups(
        ref DropGroupBuffer candidates,
        MonsterDefinition monster,
        ICollection<DropItemGroup> groups)
    {
        if (groups is IList<DropItemGroup> indexed)
        {
            for (var index = 0; index < indexed.Count; index++)
            {
                AddJewelGroup(ref candidates, monster, indexed[index]);
            }

            return;
        }

        foreach (var group in groups)
        {
            AddJewelGroup(ref candidates, monster, group);
        }
    }

    private static void AddJewelGroup(ref DropGroupBuffer candidates, MonsterDefinition monster, DropItemGroup group)
    {
        if (group.ItemType == SpecialItemType.Jewel && group.PossibleItems?.Count > 0
            && IsGroupRelevant(monster, group))
        {
            candidates.AddUnique(group);
        }
    }

    private async ValueTask<(IEnumerable<Item> Items, uint? Money)> GenerateBalanceV1DropsAsync(
        MonsterDefinition monster,
        Player player,
        GameMapDefinition map)
    {
        var contentRank = Math.Max(1, BalanceV1ContentRank.ResolveRank(monster, map));

        // Content ranks reach 400; original item-tier caches are indexed by the original monster level.
        var originalDropLevel = (int)monster[Stats.Level];

        // The designed "excellent item guaranteed after 250 eligible kills (rank >= 80)" pity is a
        // separate kill counter; jewel upgrade pity is honoured via Item.JewelUpgradeFailures in
        // UpgradeItemLevelJewelConsumeHandlerPlugIn.
        var roll = BalanceV1.RollLoot(
            contentRank,
            this._randomizer.NextDouble(),
            this._randomizer.NextDouble(),
            this._randomizer.NextDouble());
        List<Item>? items = null;

        var equipment = roll.Equipment switch
        {
            BalanceV1.EquipmentDrop.Common => this.GenerateRandomItem(originalDropLevel, false),
            BalanceV1.EquipmentDrop.Excellent => this.GenerateBalanceV1ExcellentItem(originalDropLevel),
            BalanceV1.EquipmentDrop.Ancient => this.GenerateRandomAncient(),
            BalanceV1.EquipmentDrop.Socket => this.GenerateRandomItem(originalDropLevel, true),
            _ => null,
        };
        if (equipment is not null)
        {
            (items ??= new List<Item>(3)).Add(equipment);
        }

        if (roll.Jewel
            && this.SelectBalanceV1JewelGroup(monster, player, map) is { } jewelGroup
            && this.GenerateItemFromGroup(monster, jewelGroup) is { } jewel)
        {
            (items ??= new List<Item>(3)).Add(jewel);
        }

        foreach (var questGroup in await GetQuestItemGroupsAsync(player).ConfigureAwait(false))
        {
            if (IsGroupRelevant(monster, questGroup)
                && (questGroup.Chance >= 1 || this._randomizer.NextDouble() < questGroup.Chance)
                && this.GenerateItemFromGroup(monster, questGroup) is { } questItem)
            {
                (items ??= new List<Item>(3)).Add(questItem);
            }
        }

        var money = roll.Money
            ? BalanceV1.CalculateZen(contentRank, monster.Number)
            : default(uint?);
        return (items ?? Enumerable.Empty<Item>(), money);
    }

    private Item? GenerateBalanceV1ExcellentItem(int originalDropLevel)
    {
        var itemTier = originalDropLevel - this._excellentItemDropLevelDelta;
        var possible = this._catalog.GetTier(itemTier)?.Excellent;
        return possible is { Length: > 0 } ? this.GenerateRandomExcellentItem(originalDropLevel, possible) : null;
    }

    private DropItemGroup? SelectBalanceV1JewelGroup(MonsterDefinition monster, Player player, GameMapDefinition map)
    {
        DropGroupBuffer candidates = default;
        try
        {
            AddJewelGroups(ref candidates, monster, monster.DropItemGroups ?? []);
            AddJewelGroups(ref candidates, monster, player.SelectedCharacter?.DropItemGroups ?? []);
            AddJewelGroups(ref candidates, monster, map.DropItemGroups ?? []);
            return this.DrawJewelGroup(candidates.Items);
        }
        finally
        {
            candidates.Dispose();
        }
    }

    private DropItemGroup? DrawJewelGroup(ReadOnlySpan<DropItemGroup> groups)
    {
        if (groups.IsEmpty)
        {
            return null;
        }

        var totalWeight = 0.0;
        DropItemGroup? lastPositiveGroup = null;
        foreach (var group in groups)
        {
            var weight = group.Chance;
            if (double.IsFinite(weight) && weight > 0)
            {
                totalWeight += weight;
                lastPositiveGroup = group;
            }
        }

        if (lastPositiveGroup is null || !double.IsFinite(totalWeight) || totalWeight <= 0)
        {
            return null;
        }

        var threshold = this._randomizer.NextDouble() * totalWeight;
        foreach (var group in groups)
        {
            var weight = group.Chance;
            if (!double.IsFinite(weight) || weight <= 0)
            {
                continue;
            }

            if (threshold < weight)
            {
                return group;
            }

            threshold -= weight;
        }

        return lastPositiveGroup;
    }
}
