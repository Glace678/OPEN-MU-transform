// <copyright file="DropCatalogRegressionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Compare drop outcomes and consumed random draws to the pinned release.
// Entry: NUnit independent recording, allocation probe and publication stress.
// Collaborators: PlayerTestHelper, DefaultDropGenerator and isolated data-model fixtures.
// Invariant: Test inputs are ordered deterministic synthetic data, not production assets.

namespace MUnique.OpenMU.Tests;

using System.IO;
using System.Security.Cryptography;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;

/// <summary>Compare drop outcomes and consumed random draws to the pinned release.</summary>
[TestFixture]
public class DropCatalogRegressionTests
{
    /// <summary>Compare 896 equivalent kills for each profile, personal and from a real party.</summary>
    [TestCase(false)]
    [TestCase(true)]
    public async Task MatchesClassicAndBalanceV1RecordingAsync(bool balanceV1)
    {
        var fixture = CreateCatalog(balanceV1);
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var monsters = SetDropGroups(player, fixture);
        var actual = await RecordAsync(player, fixture, monsters,
            static (config, rng) => new DefaultDropGenerator(config, rng)).ConfigureAwait(false);
        // Captured using the unmodified generator at 6517a444c before replacing it with this oracle.
        var expected = balanceV1
            ? "49F58D0EA2891346C3CB2F0EE76054A9AFA2415EB6929AA586D6A535C6CD7452"
            : "642FEB6312DEC846F252B7C3322124E3280FC55697DD382CE5BE6C13C8600C14";
        Assert.That(actual, Is.EqualTo(expected));
    }

    /// <summary>Measure only the money/no-item production path after warming the array pool.</summary>
    [Test]
    public async Task AllocatesNoManagedBytesForWarmMoneyOnlySelectionsAsync()
    {
        var configuration = new DropFixtureConfiguration(false);
        var actual = new DefaultDropGenerator(configuration, new MinimumDropRandomizer());
        var monster = new DropFixtureMonster(1, 75, destructible: true);
        for (var index = 0; index < 64; index++)
        {
            monster.DropItemGroups.Add(new DropFixtureGroup(SpecialItemType.Money, 0.1));
        }

        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var current = MeasureMoneySelections(actual, monster, player);
        // The 6517a444c generator used 13,440,000 B for this same 10,000-iteration fixture.
        TestContext.WriteLine($"10,000 warmed selections: {current} allocated bytes");
        Assert.That(current, Is.Zero);
    }

    /// <summary>Exercise independent callers racing to first-touch a shared tier.</summary>
    [Test]
    public async Task SharesOrderedFirstTouchAcrossWorkersAsync()
    {
        var fixture = CreateCatalog(false);
        var generator = new DefaultDropGenerator(fixture, new MinimumDropRandomizer());
        var monster = new DropFixtureMonster(1, 83, destructible: true);
        monster.DropItemGroups.Add(new DropFixtureGroup(SpecialItemType.SocketItem, 1));
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        using var release = new System.Threading.ManualResetEventSlim(false);
        var workers = Enumerable.Range(0, 16).Select(_ => Task.Run(async () =>
        {
            release.Wait();
            var (items, money) = await generator.GenerateItemDropsAsync(monster, 1, player).ConfigureAwait(false);
            var item = items.Single();
            return (item.Definition!.Number, item.Level, item.SocketCount, money);
        })).ToArray();
        release.Set();
        var results = await Task.WhenAll(workers).WaitAsync(TimeSpan.FromSeconds(10)).ConfigureAwait(false);
        Assert.That(results.Distinct().Count(), Is.EqualTo(1));
        Assert.That(results[0].SocketCount, Is.EqualTo(1));
    }

    private static long MeasureMoneySelections(IDropGenerator generator, DropFixtureMonster monster, Player player)
    {
        for (var warm = 0; warm < 1000; warm++)
        {
            _ = generator.GenerateItemDropsAsync(monster, 200, player).GetAwaiter().GetResult();
        }

        var before = GC.GetAllocatedBytesForCurrentThread();
        for (var iteration = 0; iteration < 10_000; iteration++)
        {
            _ = generator.GenerateItemDropsAsync(monster, 200, player).GetAwaiter().GetResult();
        }

        return GC.GetAllocatedBytesForCurrentThread() - before;
    }

    private static DropFixtureConfiguration CreateCatalog(bool balanceV1)
    {
        var fixture = new DropFixtureConfiguration(balanceV1);
        for (var number = 1; number <= 80; number++)
        {
            var definition = new DropFixtureItem
            {
                Group = 0,
                Number = (short)number,
                DropsFromMonsters = true,
                DropLevel = (byte)(number * 3),
                MaximumItemLevel = 15,
                MaximumDropLevel = (byte)(number * 3 + 10),
                Durability = 35,
                Skill = new Skill { Number = 12 },
                ItemSlot = new DropFixtureSlot(),
                MaximumSockets = number % 2 == 0 ? 3 : 0,
            };
            definition.QualifiedCharacters.Add(new CharacterClass());
            definition.PossibleItemOptions.Add(new DropFixtureOptionGroup(0.81f, 3,
                new DropFixtureOption(1, ItemOptionTypes.Luck),
                new DropFixtureOption(2, ItemOptionTypes.Option, 3, 2, 2, 4)));
            definition.PossibleItemOptions.Add(new DropFixtureOptionGroup(0.52f, 3,
                new DropFixtureOption(3, ItemOptionTypes.Excellent),
                new DropFixtureOption(4, ItemOptionTypes.Excellent),
                new DropFixtureOption(5, ItemOptionTypes.Excellent)));
            if (number % 3 == 0)
            {
                definition.PossibleItemSetGroups.Add(new DropFixtureSet(definition));
            }

            fixture.Items.Add(definition);
        }

        return fixture;
    }

    private static DropFixtureMonster[] SetDropGroups(Player player, DropFixtureConfiguration config)
    {
        var jewel = new DropFixtureItem { Group = 14, Number = 14, Durability = 1, MaximumItemLevel = 3 };
        var questItem = new DropFixtureItem { Group = 13, Number = 2, Durability = 1, MaximumItemLevel = 2 };
        var jewelGroup = new DropFixtureGroup(SpecialItemType.Jewel, 0.3, jewel);
        var questGroup = new DropFixtureGroup(SpecialItemType.RandomItem, 0.73, questItem) { ItemLevel = 1 };
        var questStates = new List<CharacterQuestState> { new() { ActiveQuest = new DropFixtureQuest(questGroup) } };
        Mock.Get(player.SelectedCharacter!).Setup(character => character.QuestStates).Returns(questStates);
        player.SelectedCharacter!.DropItemGroups.Add(jewelGroup);
        player.CurrentMap!.Definition.DropItemGroups.Add(jewelGroup);
        player.CurrentMap.Definition.DropItemGroups.Add(
            new DropFixtureGroup(SpecialItemType.RandomItem, 0.7, config.Items.Take(8).ToArray()));

        return Enumerable.Range(0, 14).Select(number => CreateMonster(number, jewelGroup)).ToArray();
    }

    private static DropFixtureMonster CreateMonster(int number, DropFixtureGroup jewelGroup)
    {
        var monster = new DropFixtureMonster((short)number, 10 + (number * 17), number % 7 == 1);
        monster.DropItemGroups.Add(new DropFixtureGroup(SpecialItemType.RandomItem, 0.52));
        monster.DropItemGroups.Add(new DropFixtureGroup(SpecialItemType.Money, 0.2));
        monster.DropItemGroups.Add(new DropFixtureGroup(SpecialItemType.Excellent, 0.75));
        monster.DropItemGroups.Add(new DropFixtureGroup(SpecialItemType.Ancient, 0.25));
        monster.DropItemGroups.Add(new DropFixtureGroup(SpecialItemType.SocketItem, 0.34));
        monster.DropItemGroups.Add(jewelGroup);
        return monster;
    }

    private static async Task<string> RecordAsync(Player player, DropFixtureConfiguration fixture,
        DropFixtureMonster[] monsters, Func<GameConfiguration, IRandomizer, IDropGenerator> create)
    {
        using var bytes = new MemoryStream();
        using var writer = new BinaryWriter(bytes);
        var generator = create(fixture, new RecordedDropRandomizer(54437, writer));
        for (var seedRun = 0; seedRun < 64; seedRun++)
        {
            if (seedRun == 32)
            {
                var party = new PartyManager(5, NullLogger<Party>.Instance).CreateParty();
                _ = await party.AddAsync(player).ConfigureAwait(false);
            }

            foreach (var monster in monsters)
            {
                var (items, money) = await generator.GenerateItemDropsAsync(monster, 197, player)
                    .ConfigureAwait(false);
                RecordOutcome(writer, items, money);
            }
        }

        if (player.Party is { } activeParty)
        {
            await activeParty.KickMySelfAsync(player).ConfigureAwait(false);
        }

        writer.Flush();
        return Convert.ToHexString(SHA256.HashData(bytes.ToArray()));
    }

    private static void RecordOutcome(BinaryWriter writer, IEnumerable<Item> items, uint? money)
    {
        writer.Write((byte)128);
        writer.Write(money ?? 0);
        foreach (var item in items)
        {
            writer.Write(item.Definition!.Group);
            writer.Write(item.Definition.Number);
            writer.Write(item.Level);
            writer.Write(item.Durability);
            writer.Write(item.HasSkill);
            writer.Write(item.SocketCount);
            writer.Write(item.ItemOptions.Count);
            foreach (var option in item.ItemOptions)
            {
                writer.Write(option.ItemOption!.Number);
                writer.Write(option.Level);
            }

            writer.Write(item.ItemSetGroups.Count);
        }
    }
}
