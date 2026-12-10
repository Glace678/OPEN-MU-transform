// <copyright file="GroupedDropDurabilityTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Verify fresh grouped drops have durability for their final level and quality.
// Entry: The production GenerateItemDrop method used by item boxes and fixed-level groups.
// Invariant: Level draws, option draws and their order do not change.
namespace MUnique.OpenMU.Tests;

using System.IO;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;

/// <summary>Tests final durability of freshly generated item-box rewards.</summary>
[TestFixture]
public class GroupedDropDurabilityTests
{
    /// <summary>Initializes durability after the final box level and quality are known.</summary>
    [TestCase(SpecialItemType.RandomItem, 0, 15)]
    [TestCase(SpecialItemType.RandomItem, 6, 15)]
    [TestCase(SpecialItemType.RandomItem, 7, 15)]
    [TestCase(SpecialItemType.RandomItem, 8, 15)]
    [TestCase(SpecialItemType.RandomItem, 9, 15)]
    [TestCase(SpecialItemType.RandomItem, 15, 15)]
    [TestCase(SpecialItemType.RandomItem, 15, 9)]
    [TestCase(SpecialItemType.Excellent, 0, 15)]
    [TestCase(SpecialItemType.Excellent, 6, 15)]
    [TestCase(SpecialItemType.Excellent, 15, 9)]
    [TestCase(SpecialItemType.Ancient, 0, 15)]
    [TestCase(SpecialItemType.Ancient, 6, 15)]
    [TestCase(SpecialItemType.Ancient, 15, 9)]
    public void ItemBoxUsesFinalLevelDurability(SpecialItemType quality, byte requestedLevel, byte maximumLevel)
    {
        var definition = CreateEquipment(quality, maximumLevel);
        var configuration = new DropFixtureConfiguration(false);
        configuration.Items.Add(definition);
        var group = new Mock<ItemDropItemGroup>();
        group.Setup(value => value.PossibleItems).Returns(new[] { definition });
        group.Object.ItemType = quality;
        group.Object.MinimumLevel = requestedLevel;
        group.Object.MaximumLevel = requestedLevel;
        using var trace = new MemoryStream();
        using var writer = new BinaryWriter(trace);
        var generator = new DefaultDropGenerator(configuration, new RecordedDropRandomizer(54437, writer));

        var item = generator.GenerateItemDrop(group.Object);

        Assert.That(item, Is.Not.Null);
        Assert.Multiple(() =>
        {
            Assert.That(item!.Level, Is.EqualTo(Math.Min(requestedLevel, maximumLevel)));
            Assert.That(item.Durability, Is.EqualTo(item.GetMaximumDurabilityOfOnePiece()));
            Assert.That(item.IsExcellent(), Is.EqualTo(quality == SpecialItemType.Excellent));
            Assert.That(item.IsAncient(), Is.EqualTo(quality == SpecialItemType.Ancient));
            Assert.That(trace.ToArray(), Is.EqualTo(ExpectedBoxDraws(quality, requestedLevel)));
        });
    }

    /// <summary>Applies the same rule to fixed-level drops outside item boxes.</summary>
    [TestCase(SpecialItemType.RandomItem)]
    [TestCase(SpecialItemType.Excellent)]
    [TestCase(SpecialItemType.Ancient)]
    public void FixedLevelGroupUsesFinalLevelDurability(SpecialItemType quality)
    {
        var definition = CreateEquipment(quality, 15);
        var configuration = new DropFixtureConfiguration(false);
        configuration.Items.Add(definition);
        var group = new DropFixtureGroup(quality, 1, definition) { ItemLevel = 6 };
        var generator = new DefaultDropGenerator(configuration, new MinimumDropRandomizer());

        var item = generator.GenerateItemDrop(group);

        Assert.That(item, Is.Not.Null);
        Assert.That(item!.Level, Is.EqualTo(6));
        Assert.That(item.Durability, Is.EqualTo(item.GetMaximumDurabilityOfOnePiece()));
    }

    /// <summary>Non-wearable drops still represent one piece rather than equipment durability.</summary>
    [Test]
    public void NonWearableDropStillContainsOnePiece()
    {
        var definition = new DropFixtureItem { Group = 14, Number = 14, Durability = 1, MaximumItemLevel = 15 };
        var group = new DropFixtureGroup(SpecialItemType.Jewel, 1, definition) { ItemLevel = 6 };
        var generator = new DefaultDropGenerator(new DropFixtureConfiguration(false), new MinimumDropRandomizer());

        var item = generator.GenerateItemDrop(group);

        Assert.That(item, Is.Not.Null);
        Assert.That(item!.Level, Is.EqualTo(6));
        Assert.That(item.Durability, Is.EqualTo(1));
    }

    /// <summary>Uses the actual initialized Season Six Box of Luck group and equipment definitions.</summary>
    [Test]
    public async Task SeasonSixBoxOfLuckCreatesFullDurabilityEquipmentAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance)
            .CreateInitialDataAsync(1, false).ConfigureAwait(false);
        using var read = provider.CreateNewConfigurationContext();
        var configuration = (await read.GetAsync<GameConfiguration>().ConfigureAwait(false)).Single();
        var box = configuration.Items.Single(item => item.Group == 14 && item.Number == 11);
        var group = box.DropItems.OfType<ItemDropItemGroup>().Single(value =>
            value.SourceItemLevel == 0 && value.ItemType == SpecialItemType.RandomItem);
        var generator = new DefaultDropGenerator(configuration, new MinimumDropRandomizer());

        var item = generator.GenerateItemDrop(group);

        Assert.That(item, Is.Not.Null);
        Assert.That(item!.Definition!.Group, Is.Zero);
        Assert.That(item.Definition.Number, Is.EqualTo(3));
        Assert.That(item.Level, Is.EqualTo(6));
        Assert.That(item.Durability, Is.EqualTo(item.GetMaximumDurabilityOfOnePiece()));
    }

    private static DropFixtureItem CreateEquipment(SpecialItemType quality, byte maximumLevel)
    {
        var definition = new DropFixtureItem
        {
            Group = 0,
            Number = 3,
            Durability = 35,
            MaximumItemLevel = maximumLevel,
            ItemSlot = new DropFixtureSlot(),
            DropsFromMonsters = true,
        };
        if (quality == SpecialItemType.Excellent)
        {
            definition.PossibleItemOptions.Add(new DropFixtureOptionGroup(1, 1,
                new DropFixtureOption(1, ItemOptionTypes.Excellent)));
        }
        else if (quality == SpecialItemType.Ancient)
        {
            definition.PossibleItemSetGroups.Add(new DropFixtureSet(definition));
        }

        return definition;
    }

    private static byte[] ExpectedBoxDraws(SpecialItemType quality, byte requestedLevel)
    {
        using var trace = new MemoryStream();
        using var writer = new BinaryWriter(trace);
        // Candidate selection, then quality selection and ancient bonus selection, then final box level.
        WriteIntegerDraw(writer, 0, 1);
        if (quality is SpecialItemType.Excellent or SpecialItemType.Ancient)
        {
            WriteIntegerDraw(writer, 0, 1);
        }

        if (quality == SpecialItemType.Ancient)
        {
            WriteIntegerDraw(writer, 0, 3);
        }

        WriteIntegerDraw(writer, requestedLevel, requestedLevel + 1);
        return trace.ToArray();
    }

    private static void WriteIntegerDraw(BinaryWriter writer, int minimum, int maximum)
    {
        writer.Write((byte)5);
        writer.Write(minimum);
        writer.Write(maximum);
    }
}
