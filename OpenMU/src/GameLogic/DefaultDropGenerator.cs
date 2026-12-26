// <copyright file="DefaultDropGenerator.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 普通怪物与事件的实际掉落生成入口。
// DefaultDropGenerator 的掉落生成接口
// 使用角色、地图、随机源和 BalanceV1。
// 保持随机采样次数及顺序。
namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>
/// The default drop generator.
/// </summary>
public partial class DefaultDropGenerator : IDropGenerator
{
    /// <summary>
    /// The amount of money which is dropped at least, and added to the gained experience.
    /// </summary>
    private const int BaseMoneyDrop = 7;
    private const int SkillDropChancePercent = 50;

    private const byte DefaultMaxItemOptionLevelDrop = 3;
    private const byte MinItemOptionLevelDrop = 1;
    private const byte MaxItemOptionLevelDrop = 4;

    private readonly IRandomizer _randomizer;
    private readonly DropCatalogIndex _catalog;
    private readonly byte _excellentItemDropLevelDelta;
    private readonly bool _balanceV1Enabled;

    /// <summary>
    /// Initializes a new instance of the <see cref="DefaultDropGenerator" /> class.
    /// </summary>
    /// <param name="config">The configuration.</param>
    /// <param name="randomizer">The randomizer.</param>
    public DefaultDropGenerator(GameConfiguration config, IRandomizer randomizer)
    {
        BalanceV1.ValidateProfileMarkers(config);
        this._balanceV1Enabled = BalanceV1.IsEnabled(config);
        this._excellentItemDropLevelDelta = config.ExcellentItemDropLevelDelta;
        this._randomizer = randomizer;
        var maximumOption = IsValidOptionLevelDrop(config.MaximumItemOptionLevelDrop)
            ? config.MaximumItemOptionLevelDrop
            : DefaultMaxItemOptionLevelDrop;
        this._catalog = new DropCatalogIndex(config.Items, maximumOption);
    }

    /// <inheritdoc/>
    public ValueTask<(IEnumerable<Item> Items, uint? Money)> GenerateItemDropsAsync(
        MonsterDefinition monster,
        int gainedExperience,
        Player player)
    {
        return this.GenerateItemDropsAsync(monster, gainedExperience, player, null);
    }

    /// <inheritdoc/>
    public async ValueTask<(IEnumerable<Item> Items, uint? Money)> GenerateItemDropsAsync(
        MonsterDefinition monster,
        int gainedExperience,
        Player player,
        GameMapDefinition? mapDefinition)
    {
        var character = player.SelectedCharacter;
        var map = mapDefinition ?? player.CurrentMap?.Definition;
        if (map is null || character is null)
        {
            return ([], null);
        }

        if (this._balanceV1Enabled && monster.ObjectKind == NpcObjectKind.Monster)
        {
            return await this.GenerateBalanceV1DropsAsync(monster, player, map).ConfigureAwait(false);
        }

        DropGroupBuffer guaranteed = default;
        DropGroupBuffer chance = default;
        try
        {
            PartitionDropGroups(ref guaranteed, ref chance, monster.DropItemGroups ?? []);
            if (monster.ObjectKind != NpcObjectKind.Destructible)
            {
                PartitionDropGroups(ref guaranteed, ref chance, character.DropItemGroups ?? [], monster);
                PartitionDropGroups(ref guaranteed, ref chance, map.DropItemGroups ?? [], monster);
                var questGroups = await GetQuestItemGroupsAsync(player).ConfigureAwait(false);
                PartitionDropGroups(ref guaranteed, ref chance, questGroups ?? [], monster);
            }

            var (items, money) = this.GenerateDrops(monster, gainedExperience, guaranteed.Items, chance.Items);
            return (items ?? Enumerable.Empty<Item>(), money > 0 ? money : null);
        }
        finally
        {
            guaranteed.Dispose();
            chance.Dispose();
        }
    }

    /// <inheritdoc/>
    public Item? GenerateItemDrop(DropItemGroup selectedGroup)
    {
        return this.GenerateItemDrop(selectedGroup, selectedGroup.PossibleItems);
    }

    /// <inheritdoc/>
    public (Item? Item, uint? Money, ItemDropEffect DropEffect) GenerateItemDrop(IEnumerable<DropItemGroup> groups)
    {
        DropGroupBuffer candidates = default;
        DropItemGroup? group;
        try
        {
            foreach (var candidate in groups)
            {
                candidates.Add(candidate);
            }

            candidates.SortByChance();
            group = this.SelectRandomGroup(candidates.Items, 1.0);
        }
        finally
        {
            candidates.Dispose();
        }

        if (group is null)
        {
            return (null, null, ItemDropEffect.Undefined);
        }

        var dropEffect = ItemDropEffect.Undefined;
        if (group is ItemDropItemGroup itemDropItemGroup)
        {
            dropEffect = itemDropItemGroup.DropEffect;

            if (group.ItemType == SpecialItemType.Money)
            {
                if (itemDropItemGroup.MoneyAmount <= 0)
                {
                    return (null, null, dropEffect);
                }

                return (null, (uint)itemDropItemGroup.MoneyAmount, dropEffect);
            }
        }

        return (this.GenerateItemDrop(group), null, dropEffect);
    }

    private static async ValueTask<IEnumerable<DropItemGroup>> GetQuestItemGroupsAsync(Player player)
    {
        if (player.SelectedCharacter is not { } character)
        {
            return [];
        }

        if (player.Party is { } party)
        {
            return await party.GetQuestDropItemGroupsAsync(player).ConfigureAwait(false);
        }

        return character.GetQuestDropItemGroups();
    }

    private static bool IsGroupRelevant(MonsterDefinition monsterDefinition, DropItemGroup group)
    {
        if (group.MinimumMonsterLevel.HasValue && monsterDefinition[Stats.Level] < group.MinimumMonsterLevel)
        {
            return false;
        }

        if (group.MaximumMonsterLevel.HasValue && monsterDefinition[Stats.Level] > group.MaximumMonsterLevel)
        {
            return false;
        }

        if (group.Monster is { } monster && !monster.Equals(monsterDefinition))
        {
            return false;
        }

        return true;
    }

    private static bool IsValidOptionLevelDrop(byte value)
        => value is >= MinItemOptionLevelDrop and <= MaxItemOptionLevelDrop;
}
