// <copyright file="DropRegressionFixture.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Configuration.Quests;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;

internal sealed class DropFixtureConfiguration : GameConfiguration
{
    internal DropFixtureConfiguration(bool balanceV1)
    {
        this.Items = new List<ItemDefinition>();
        this.GlobalBaseAttributeValues = new List<ConstValueAttribute>();
        this.MaximumItemOptionLevelDrop = 3;
        this.ExcellentItemDropLevelDelta = 7;
        if (balanceV1)
        {
            this.GlobalBaseAttributeValues.Add(new ConstValueAttribute(1,
                new AttributeDefinition { Id = BalanceV1.ProfileAttributeId }));
        }
    }
}

internal sealed class DropFixtureMonster : MonsterDefinition
{
    internal DropFixtureMonster(short number, int level, bool destructible = false)
    {
        this.Number = number;
        this.ObjectKind = destructible ? NpcObjectKind.Destructible : NpcObjectKind.Monster;
        this.NumberOfMaximumItemDrops = 4;
        this.Attributes = new List<MonsterAttribute>
        {
            new() { AttributeDefinition = Stats.Level, Value = level },
        };
        this.DropItemGroups = new List<DropItemGroup>();
    }
}

internal sealed class DropFixtureGroup : DropItemGroup
{
    internal DropFixtureGroup(SpecialItemType type, double chance, params ItemDefinition[] choices)
    {
        this.ItemType = type;
        this.Chance = chance;
        this.PossibleItems = choices;
    }
}

internal sealed class DropFixtureItem : ItemDefinition
{
    internal DropFixtureItem()
    {
        this.PossibleItemOptions = new List<ItemOptionDefinition>();
        this.PossibleItemSetGroups = new List<ItemSetGroup>();
        this.QualifiedCharacters = new List<CharacterClass>();
    }
}

internal sealed class DropFixtureOption : IncreasableItemOption
{
    internal DropFixtureOption(int number, ItemOptionType type, params int[] levels)
    {
        this.Number = number;
        this.OptionType = type;
        this.LevelDependentOptions = levels.Select(level => new ItemOptionOfLevel { Level = level }).ToArray();
    }
}

internal sealed class DropFixtureOptionGroup : ItemOptionDefinition
{
    internal DropFixtureOptionGroup(float chance, byte max, params IncreasableItemOption[] options)
    {
        this.AddChance = chance;
        this.MaximumOptionsPerItem = max;
        this.AddsRandomly = true;
        this.PossibleOptions = options;
    }
}

internal sealed class DropFixtureSet : ItemSetGroup
{
    internal DropFixtureSet(ItemDefinition item)
    {
        this.Options = new DropFixtureOptionGroup(1.0f, 1, new DropFixtureOption(0, ItemOptionTypes.AncientOption));
        this.Items = new List<ItemOfItemSet>
        {
            new()
            {
                ItemDefinition = item,
                AncientSetDiscriminator = 1,
                BonusOption = new DropFixtureOption(9, ItemOptionTypes.AncientBonus, 1, 1, 2),
            },
        };
    }
}

internal sealed class DropFixtureSlot : ItemSlotType
{
    internal DropFixtureSlot()
    {
        this.ItemSlots = new List<int> { 0 };
    }
}

internal sealed class DropFixtureQuest : QuestDefinition
{
    internal DropFixtureQuest(DropItemGroup group)
    {
        this.RequiredItems = new List<QuestItemRequirement> { new() { DropItemGroup = group } };
    }
}
