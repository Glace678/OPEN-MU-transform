// <copyright file="ItemPricingParityTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Ensure classic merchant values keep their integer and float truncation contract.
// Entry: NUnit baseline matrix and warmed allocation check.
// Collaborators: ItemPriceCalculator, DropFixtureItem and the captured baseline.
// Invariant: Tests use synthetic items and compare exact Zen, not normalized prices.

namespace MUnique.OpenMU.Tests;

using System.IO;
using System.Security.Cryptography;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;

/// <summary>Ensure classic merchant values keep their integer and float truncation contract.</summary>
[TestFixture]
public class ItemPricingParityTests
{
    private static readonly int[] SpecialItemIds =
    [
        0xF04, 0x704, 0xD0E, 0xE0E, 0xF0C, 0x100E, 0x160E, 0x1F0E, 0x290E,
        0x2A0E, 0x2B0E, 0x2C0E, 0x1E0C, 0x1F0C, 0x8D0C, 0x880C, 0x890C, 0x8A0C,
        0x8B0C, 0x8C0C, 0x8E0C, 0x8F0C, 0xF0D, 0xE0D, 0x030E, 0x060E, 0x70E,
        0xB0D, 0x70D, 0x200D, 0x210D, 0x220D, 0x230D, 0x240D, 0x250D, 0x230E,
        0x240E, 0x250E, 0x260E, 0x270E, 0x280E, 0x30D, 0x110E, 0x120E, 0x130E,
        0x140E, 0x150E, 0x90E, 0x120D, 0x100D, 0x110D, 0x1D0D, 0x140D, 0x1F0D,
        0x1C0E, 0x1D0E, 0x2D0E, 0x2E0E, 0x2F0E, 0x300E, 0x310E, 0x320E, 0x1A0C,
        0x310D, 0x320D, 0x330D, 0x340D, 0x350D, 0x650E, 0x660E, 0x670E, 0x680E,
        0x690E, 0x6A0E, 0x6B0E, 0x6C0E, 0x6D0E, 0x330E, 0x3F0E, 0x550E, 0x560E,
        0x570E, 0x5A0E,
    ];

    /// <summary>Compare special, accessory, weapon and destroyed-pet market quotes on identical inputs.</summary>
    [Test]
    public void ExactClassicIntegerMatrix()
    {
        var calculator = new ItemPriceCalculator();
        using var bytes = new MemoryStream();
        using var writer = new BinaryWriter(bytes);
        int count = 0;
        foreach (var item in CreateMatrix())
        {
            var durability = (byte)item.Durability;
            var actual = Calculate(calculator, item, durability);
            RecordQuote(writer, actual);
            count++;
        }

        Assert.That(count, Is.GreaterThan(500));
        writer.Flush();
        var checkpoint = Convert.ToHexString(SHA256.HashData(bytes.ToArray()));
        // Byte-for-byte quote tuples, captured using the unmodified calculator at 6517a444c.
        Assert.That(checkpoint, Is.EqualTo("320248081EFFD2F2DF19379077C0CFC267145E4ACB5C52F5F344AADD9D695EE4"));
    }

    /// <summary>Measure the full warm matrix for temporary and built-in persistent equipment.</summary>
    [Test]
    public void AllocatesNoManagedBytesOnWarmedItems()
    {
        var calculator = new ItemPriceCalculator();
        var temporary = CreateMatrix().ToArray();
        var persistent = temporary.Select(ToPersistentItem).ToArray();
        for (var index = 0; index < temporary.Length; index++)
        {
            var durability = (byte)temporary[index].Durability;
            Assert.That(Calculate(calculator, persistent[index], durability),
                Is.EqualTo(Calculate(calculator, temporary[index], durability)));
        }

        _ = MeasureQuotes(calculator, temporary, 5);
        _ = MeasureQuotes(calculator, persistent, 5);
        var temp = MeasureQuotes(calculator, temporary, 20);
        var saved = MeasureQuotes(calculator, persistent, 20);
        var quotes = 4 * 20 * (temporary.Length + persistent.Length);
        TestContext.WriteLine($"{quotes:N0} quotes: {temp.Bytes} temporary B, {saved.Bytes} persistent B");
        Assert.Multiple(() =>
        {
            Assert.That(temp.Bytes, Is.Zero);
            Assert.That(saved.Bytes, Is.Zero);
            Assert.That(temp.Sum, Is.Positive);
            Assert.That(saved.Sum, Is.EqualTo(temp.Sum));
        });
    }

    private static (long Bytes, long Sum) MeasureQuotes(ItemPriceCalculator calculator, Item[] items, int iterations)
    {
        var before = GC.GetAllocatedBytesForCurrentThread();
        long sum = 0;
        for (var index = 0; index < iterations; index++)
        {
            foreach (var item in items)
            {
                var quote = Calculate(calculator, item, (byte)item.Durability);
                sum += quote.Buy + quote.Sell + quote.Repair + quote.FullRepair;
            }
        }

        return (GC.GetAllocatedBytesForCurrentThread() - before, sum);
    }

    private static Item ToPersistentItem(Item source)
    {
        var item = new MUnique.OpenMU.Persistence.BasicModel.Item
        {
            Definition = source.Definition,
            Durability = source.Durability,
            HasSkill = source.HasSkill,
            Level = source.Level,
        };
        foreach (var option in source.ItemOptions)
        {
            item.RawItemOptions.Add(new MUnique.OpenMU.Persistence.BasicModel.ItemOptionLink
            {
                ItemOption = option.ItemOption,
                Level = option.Level,
            });
        }

        foreach (var set in source.ItemSetGroups)
        {
            item.RawItemSetGroups.Add(new MUnique.OpenMU.Persistence.BasicModel.ItemOfItemSet
            {
                AncientSetDiscriminator = set.AncientSetDiscriminator,
            });
        }

        return item;
    }

    private static (long Buy, long Sell, long Repair, long FullRepair) Calculate(
        ItemPriceCalculator calculator, Item item, byte durability)
        => (calculator.CalculateFinalBuyingPrice(item), calculator.CalculateSellingPrice(item, durability),
            calculator.CalculateRepairPrice(item, true), calculator.CalculateRepairPrice(item, false));

    private static void RecordQuote(BinaryWriter writer, (long Buy, long Sell, long Repair, long FullRepair) quote)
    {
        writer.Write(quote.Buy);
        writer.Write(quote.Sell);
        writer.Write(quote.Repair);
        writer.Write(quote.FullRepair);
    }

    private static IEnumerable<Item> CreateMatrix()
    {
        byte[] levels = [0, 1, 2, 5, 8, 11, 15];
        byte[] durabilities = [0, 1, 28, 63, 134, 255];
        foreach (var id in SpecialItemIds)
        {
            foreach (var level in levels)
            {
                yield return new TemporaryItem
                {
                    Definition = new DropFixtureItem
                    {
                        Number = (short)(id >> 8),
                        Group = (byte)id,
                        Durability = 255,
                    },
                    Level = level,
                    Durability = durabilities[level % durabilities.Length],
                };
            }
        }

        foreach (var (group, number) in new (byte, short)[]
                 {
                     (0, 45), (5, 22), (6, 4), (8, 22), (12, 4), (12, 44),
                     (13, 4), (13, 5), (13, 37), (14, 6), (15, 8),
                 })
        {
            foreach (var level in levels)
            {
                foreach (var durability in durabilities)
                {
                    yield return CreateEquipment(group, number, level, durability);
                }
            }
        }
    }

    private static Item CreateEquipment(byte group, short number, byte level, byte durability)
    {
        var definition = new DropFixtureItem
        {
            Group = group,
            Number = number,
            DropLevel = 110,
            MaximumItemLevel = 15,
            Durability = 200,
            Width = 2,
            Height = 2,
            Skill = new Skill { Number = group == 8 ? (short)66 : (short)19 },
            ItemSlot = new DropFixtureSlot(),
            Value = group is 14 or 15 ? 12 : 0,
            PetExperienceFormula = group == 13 && number is 4 or 5 ? "level" : null,
        };
        var item = new TemporaryItem
        {
            Definition = definition,
            Durability = durability,
            Level = level,
            HasSkill = true,
        };
        AddOptions(item, level);
        return item;
    }

    private static void AddOptions(Item item, byte level)
    {
        item.ItemOptions.Add(new ItemOptionLink { ItemOption = new DropFixtureOption(1, ItemOptionTypes.Luck) });
        item.ItemOptions.Add(new ItemOptionLink
        {
            ItemOption = new DropFixtureOption(2, ItemOptionTypes.Option),
            Level = level % 5,
        });
        item.ItemOptions.Add(new ItemOptionLink { ItemOption = new DropFixtureOption(3, ItemOptionTypes.Excellent) });
        item.ItemOptions.Add(new ItemOptionLink { ItemOption = new DropFixtureOption(4, ItemOptionTypes.GuardianOption) });
        item.ItemOptions.Add(new ItemOptionLink { ItemOption = new DropFixtureOption(5, ItemOptionTypes.Wing) });
        item.ItemOptions.Add(new ItemOptionLink { ItemOption = new DropFixtureOption(6, ItemOptionTypes.HarmonyOption) });
        item.ItemOptions.Add(new ItemOptionLink { ItemOption = new DropFixtureOption(7, ItemOptionTypes.SocketOption) });
        if (level % 2 == 0)
        {
            item.ItemSetGroups.Add(new ItemOfItemSet { AncientSetDiscriminator = 1 });
        }
    }
}
