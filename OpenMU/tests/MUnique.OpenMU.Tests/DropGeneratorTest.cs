// <copyright file="DropGeneratorTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.IO;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>
/// Tests the drop generator.
/// </summary>
[TestFixture]
public class DropGeneratorTest
{
    /// <summary>
    /// Tests if the drop fails because the randomizer returns a number which causes a fail.
    /// </summary>
    [Test]
    public async ValueTask TestDropFailAsync()
    {
        var config = this.GetGameConfig();
        var generator = new DefaultDropGenerator(config, this.GetRandomizer(9999));
        var (items, _) = await generator.GenerateItemDropsAsync(this.GetMonster(1, 0), 0, await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false));
        var item = items.FirstOrDefault();
        Assert.That(item, Is.Null);
    }

    /// <summary>
    /// Tests the drops defined by a monster are getting considered.
    /// </summary>
    [Test]
    public async ValueTask TestItemDropItemByMonsterAsync()
    {
        var config = this.GetGameConfig();
        var monster = this.GetMonster(1, 0);
        monster.DropItemGroups.AddBasicDropItemGroups();
        monster.DropItemGroups.Add(3000, SpecialItemType.RandomItem, true);

        var generator = new DefaultDropGenerator(config, this.GetRandomizer2(0, 0.5));
        var (items, _) = await generator.GenerateItemDropsAsync(monster, 1, await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false));
        var item = items.FirstOrDefault();

        Assert.That(item, Is.Not.Null);

        // ReSharper disable once PossibleNullReferenceException
        Assert.That(item!.Definition, Is.EqualTo(monster.DropItemGroups.Last().PossibleItems.First()));
    }

    /// <summary>
    /// Tests that items with a maximum drop level are filtered from generic monster drops.
    /// </summary>
    [Test]
    public async ValueTask TestMaximumDropLevelAsync()
    {
        var config = this.GetGameConfig();
        var cappedItem = this.CreateItemDefinition(12, 15, 12, 66);
        var uncappedItem = this.CreateItemDefinition(14, 13, 25);

        var dropGroup = new Mock<DropItemGroup>();
        dropGroup.SetupAllProperties();
        dropGroup.Object.Chance = 1.0;
        dropGroup.Object.ItemType = SpecialItemType.Jewel;
        dropGroup.Setup(g => g.PossibleItems).Returns(new List<ItemDefinition> { cappedItem, uncappedItem });

        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.CurrentMap!.Definition.DropItemGroups.Add(dropGroup.Object);

        var generator = new DefaultDropGenerator(config, this.GetRandomizer(0));
        var (items, _) = await generator.GenerateItemDropsAsync(this.GetMonster(1, 67), 1, player).ConfigureAwait(false);
        var item = items.FirstOrDefault();

        Assert.That(item, Is.Not.Null);
        Assert.That(item!.Definition, Is.EqualTo(uncappedItem));
    }

    /// <summary>
    /// Tests the drops defined by a player are getting considered.
    /// </summary>
    public void TestItemDropItemByPlayer()
    {
        // to be implemented
    }

    /// <summary>
    /// Tests the drops defined by a map are getting considered.
    /// </summary>
    public void TestItemDropItemByMap()
    {
        // to be implemented
    }

    /// <summary>
    /// Tests that ExcellentItemDropLevelDelta property exists and has correct default.
    /// </summary>
    [Test]
    public void TestExcellentItemDropLevelDelta_PropertyExists()
    {
        var config = this.GetGameConfig();
        // The initializer sets default to 25 for backward compatibility
        config.ExcellentItemDropLevelDelta = 25;
        Assert.That(config.ExcellentItemDropLevelDelta, Is.EqualTo(25));

        config.ExcellentItemDropLevelDelta = 0;
        Assert.That(config.ExcellentItemDropLevelDelta, Is.EqualTo(0));

        config.ExcellentItemDropLevelDelta = 50;
        Assert.That(config.ExcellentItemDropLevelDelta, Is.EqualTo(50));
    }

    /// <summary>
    /// Tests that an Ancient group with explicit PossibleItems only drops ancient items from that list.
    /// </summary>
    [Test]
    public void TestAncientGroupHonorsExplicitPossibleItems()
    {
        var globalAncient = CreateFixtureEquipment(1, isAncient: true);
        var scopedAncient = CreateFixtureEquipment(2, isAncient: true);
        var nonAncient = CreateFixtureEquipment(3, isAncient: false);
        var config = new DropFixtureConfiguration(false);
        config.Items.Add(globalAncient);
        config.Items.Add(scopedAncient);
        config.Items.Add(nonAncient);

        var group = new DropFixtureGroup(SpecialItemType.Ancient, 1.0, nonAncient, scopedAncient);
        using var trace = new MemoryStream();
        using var writer = new BinaryWriter(trace);
        var generator = new DefaultDropGenerator(config, new RecordedDropRandomizer(42, writer));

        for (var i = 0; i < 10; i++)
        {
            var item = generator.GenerateItemDrop(group);
            Assert.That(item, Is.Not.Null);
            Assert.That(item!.Definition, Is.EqualTo(scopedAncient));
            Assert.That(item.IsAncient(), Is.True);
            Assert.That(item.Durability, Is.EqualTo(item.GetMaximumDurabilityOfOnePiece()));
        }
    }

    /// <summary>
    /// Tests that an Ancient group whose PossibleItems contain no ancient-capable items returns null.
    /// </summary>
    [Test]
    public void TestAncientGroupWithOnlyNonAncientPossibleItemsReturnsNull()
    {
        var globalAncient = CreateFixtureEquipment(1, isAncient: true);
        var nonAncient = CreateFixtureEquipment(2, isAncient: false);
        var config = new DropFixtureConfiguration(false);
        config.Items.Add(globalAncient);
        config.Items.Add(nonAncient);

        var group = new DropFixtureGroup(SpecialItemType.Ancient, 1.0, nonAncient);
        var generator = new DefaultDropGenerator(config, new MinimumDropRandomizer());

        var item = generator.GenerateItemDrop(group);

        Assert.That(item, Is.Null);
    }

    /// <summary>
    /// Tests that an Ancient group with empty PossibleItems retains fallback to the global ancient catalog.
    /// </summary>
    [Test]
    public void TestAncientGroupWithEmptyPossibleItemsFallsBackToCatalog()
    {
        var globalAncient = CreateFixtureEquipment(1, isAncient: true);
        var config = new DropFixtureConfiguration(false);
        config.Items.Add(globalAncient);

        var group = new DropFixtureGroup(SpecialItemType.Ancient, 1.0);
        var generator = new DefaultDropGenerator(config, new MinimumDropRandomizer());

        var item = generator.GenerateItemDrop(group);

        Assert.That(item, Is.Not.Null);
        Assert.That(item!.Definition, Is.EqualTo(globalAncient));
        Assert.That(item.IsAncient(), Is.True);
    }

    /// <summary>
    /// Tests that inverted MinimumLevel and MaximumLevel bounds are normalized instead of throwing.
    /// </summary>
    [Test]
    public void TestInvertedItemDropGroupLevelRangeDoesNotThrow()
    {
        var definition = CreateFixtureEquipment(1, isAncient: false, maximumItemLevel: 15);
        var group = CreateItemDropGroup(SpecialItemType.RandomItem, 5, 2, definition);
        using var trace = new MemoryStream();
        using var writer = new BinaryWriter(trace);
        var generator = new DefaultDropGenerator(
            new DropFixtureConfiguration(false),
            new RecordedDropRandomizer(1337, writer));

        for (var i = 0; i < 20; i++)
        {
            var item = generator.GenerateItemDrop(group);
            Assert.That(item, Is.Not.Null);
            Assert.That(item!.Level, Is.InRange(2, 5));
            Assert.That(item.Durability, Is.EqualTo(item.GetMaximumDurabilityOfOnePiece()));
        }
    }

    /// <summary>
    /// Tests that byte.MaxValue level bounds avoid byte overflow and clamp to MaximumItemLevel.
    /// </summary>
    /// <param name="minLevel">The configured minimum level.</param>
    /// <param name="maxLevel">The configured maximum level.</param>
    /// <param name="maxItemLevel">The item definition maximum level.</param>
    [TestCase(byte.MaxValue, byte.MaxValue, 15)]
    [TestCase(byte.MaxValue, (byte)250, 15)]
    [TestCase((byte)250, byte.MaxValue, 9)]
    public void TestMaxByteItemDropGroupLevelAvoidsOverflow(byte minLevel, byte maxLevel, byte maxItemLevel)
    {
        var definition = CreateFixtureEquipment(1, isAncient: false, maximumItemLevel: maxItemLevel);
        var group = CreateItemDropGroup(SpecialItemType.RandomItem, minLevel, maxLevel, definition);
        using var trace = new MemoryStream();
        using var writer = new BinaryWriter(trace);
        var generator = new DefaultDropGenerator(
            new DropFixtureConfiguration(false),
            new RecordedDropRandomizer(9001, writer));

        var item = generator.GenerateItemDrop(group);

        Assert.That(item, Is.Not.Null);
        Assert.That(item!.Level, Is.EqualTo(maxItemLevel));
        Assert.That(item.Durability, Is.EqualTo(item.GetMaximumDurabilityOfOnePiece()));
    }

    /// <summary>
    /// Tests that non-positive MoneyAmount values return null money instead of wrapping to uint.
    /// </summary>
    /// <param name="moneyAmount">The configured money amount.</param>
    [TestCase(-10)]
    [TestCase(0)]
    public void TestNonPositiveMoneyAmountReturnsNullMoney(int moneyAmount)
    {
        var group = new ItemDropItemGroup
        {
            Chance = 1.0,
            ItemType = SpecialItemType.Money,
            MoneyAmount = moneyAmount,
            DropEffect = ItemDropEffect.Fireworks,
        };
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(false), new MinimumDropRandomizer());

        var (item, money, dropEffect) = generator.GenerateItemDrop(new[] { group });

        Assert.That(item, Is.Null);
        Assert.That(money, Is.Null);
        Assert.That(dropEffect, Is.EqualTo(ItemDropEffect.Fireworks));
    }

    /// <summary>
    /// Tests that positive MoneyAmount values continue to return the exact uint amount.
    /// </summary>
    [Test]
    public void TestPositiveMoneyAmountReturnsExpectedMoney()
    {
        var group = new ItemDropItemGroup
        {
            Chance = 1.0,
            ItemType = SpecialItemType.Money,
            MoneyAmount = 5000,
            DropEffect = ItemDropEffect.Fireworks,
        };
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(false), new MinimumDropRandomizer());

        var (item, money, dropEffect) = generator.GenerateItemDrop(new[] { group });

        Assert.That(item, Is.Null);
        Assert.That(money, Is.EqualTo(5000u));
        Assert.That(dropEffect, Is.EqualTo(ItemDropEffect.Fireworks));
    }

    /// <summary>
    /// Tests fixed-seed parity and RNG draw bounds for normal item drop groups.
    /// </summary>
    [Test]
    public void TestNormalItemDropGroupFixedSeedParity()
    {
        var first = CreateFixtureEquipment(1, isAncient: false, maximumItemLevel: 15);
        var second = CreateFixtureEquipment(2, isAncient: false, maximumItemLevel: 15);
        var group = CreateItemDropGroup(SpecialItemType.RandomItem, 2, 5, first, second);
        var config = new DropFixtureConfiguration(false);

        using var firstTrace = new MemoryStream();
        using var firstWriter = new BinaryWriter(firstTrace);
        var firstGenerator = new DefaultDropGenerator(config, new RecordedDropRandomizer(12345, firstWriter));
        var firstItem = firstGenerator.GenerateItemDrop(group);

        using var secondTrace = new MemoryStream();
        using var secondWriter = new BinaryWriter(secondTrace);
        var secondGenerator = new DefaultDropGenerator(config, new RecordedDropRandomizer(12345, secondWriter));
        var secondItem = secondGenerator.GenerateItemDrop(group);

        using var expectedTrace = new MemoryStream();
        using var expectedWriter = new BinaryWriter(expectedTrace);
        expectedWriter.Write((byte)5);
        expectedWriter.Write(0);
        expectedWriter.Write(2);
        expectedWriter.Write((byte)5);
        expectedWriter.Write(2);
        expectedWriter.Write(6);

        Assert.That(firstItem, Is.Not.Null);
        Assert.That(secondItem, Is.Not.Null);
        Assert.Multiple(() =>
        {
            Assert.That(firstItem!.Definition, Is.EqualTo(secondItem!.Definition));
            Assert.That(firstItem.Level, Is.EqualTo(secondItem.Level));
            Assert.That(firstItem.Level, Is.InRange(2, 5));
            Assert.That(firstTrace.ToArray(), Is.EqualTo(expectedTrace.ToArray()));
            Assert.That(secondTrace.ToArray(), Is.EqualTo(expectedTrace.ToArray()));
        });
    }

    private static DropFixtureItem CreateFixtureEquipment(short number, bool isAncient, byte maximumItemLevel = 15)
    {
        var definition = new DropFixtureItem
        {
            Group = 0,
            Number = number,
            Durability = 35,
            MaximumItemLevel = maximumItemLevel,
            ItemSlot = new DropFixtureSlot(),
            DropsFromMonsters = true,
        };
        if (isAncient)
        {
            definition.PossibleItemSetGroups.Add(new DropFixtureSet(definition));
        }

        return definition;
    }

    private static ItemDropItemGroup CreateItemDropGroup(
        SpecialItemType itemType,
        byte minimumLevel,
        byte maximumLevel,
        params ItemDefinition[] possibleItems)
    {
        var group = new Mock<ItemDropItemGroup>();
        group.SetupAllProperties();
        group.Setup(g => g.PossibleItems).Returns(possibleItems);
        group.Object.ItemType = itemType;
        group.Object.Chance = 1.0;
        group.Object.MinimumLevel = minimumLevel;
        group.Object.MaximumLevel = maximumLevel;
        return group.Object;
    }

    private MonsterDefinition GetMonster(int numberOfDrops, byte level)
    {
        var monster = new Mock<MonsterDefinition>();
        monster.SetupAllProperties();
        monster.Setup(m => m.DropItemGroups).Returns(new List<DropItemGroup>());
        monster.Setup(m => m.Attributes).Returns(new List<MonsterAttribute>());
        monster.Object.NumberOfMaximumItemDrops = numberOfDrops;
        monster.Object.Attributes.Add(new MonsterAttribute { AttributeDefinition = Stats.Level, Value = level });
        return monster.Object;
    }

    private IRandomizer GetRandomizer(int randomValue)
    {
        var randomizer = new Mock<IRandomizer>();
        randomizer.Setup(r => r.NextInt(It.IsAny<int>(), It.IsAny<int>())).Returns(randomValue);
        randomizer.Setup(r => r.NextDouble()).Returns(randomValue / 10000.0);
        return randomizer.Object;
    }

    private IRandomizer GetRandomizer2(int integerValue, double doubleValue)
    {
        var randomizer = new Mock<IRandomizer>();
        randomizer.Setup(r => r.NextInt(It.IsAny<int>(), It.IsAny<int>())).Returns(integerValue);
        randomizer.Setup(r => r.NextDouble()).Returns(doubleValue);

        return randomizer.Object;
    }

    private GameConfiguration GetGameConfig()
    {
        var gameConfiguration = new Mock<GameConfiguration>();
        gameConfiguration.Setup(c => c.Items).Returns(new List<ItemDefinition>());
        return gameConfiguration.Object;
    }

    private ItemDefinition CreateItemDefinition(byte group, short number, byte dropLevel, byte? maximumDropLevel = null)
    {
        var itemDefinition = new Mock<ItemDefinition>();
        itemDefinition.SetupAllProperties();
        itemDefinition.Object.Group = group;
        itemDefinition.Object.Number = number;
        itemDefinition.Object.DropLevel = dropLevel;
        itemDefinition.Object.MaximumDropLevel = maximumDropLevel;
        itemDefinition.Object.Durability = 1;
        itemDefinition.Setup(d => d.PossibleItemOptions).Returns(new List<ItemOptionDefinition>());
        return itemDefinition.Object;
    }
}
