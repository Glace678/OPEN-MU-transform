// <copyright file="SoloTidesTravelQuoteTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Buffers.Binary;
using System.IO;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameServer.RemoteView.Character;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.Updates;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;

/// <summary>Authoritative travel has the same paid Zen and class-effective unlock as normal movement.</summary>
[TestFixture]
public class SoloTidesTravelQuoteTests
{
    /// <summary>Both stock aliases quote 240 and the actual low Zen tariff, without affecting an older profile.</summary>
    [Test]
    public async Task RealSeasonSixQuoteMatchesBothRaklionAliasesAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false).ConfigureAwait(false);
        using var read = provider.CreateNewConfigurationContext();
        var configuration = (await read.GetAsync<GameConfiguration>().ConfigureAwait(false)).Single();
        var standard = new MUnique.OpenMU.Persistence.BasicModel.Character
        {
            CharacterClass = configuration.CharacterClasses.Single(c => c.Number == 0),
        };
        using var write = provider.CreateNewContext(configuration);
        new SoloBalanceInitializer(write, configuration).Initialize();
        await new SoloCombatBalanceSeason6UpdatePlugIn().ApplyUpdateAsync(write, configuration).ConfigureAwait(false);
        Assert.That(configuration.WarpList.Single(w => w.Index == 34).LevelRequirement, Is.EqualTo(280));
        Assert.That(SoloTidesTravelQuotePacket.Create(configuration, standard), Is.Null);
        Assert.That(SoloTidesInitializer.TryInstall(write, configuration), Is.True);

        foreach (var characterClass in configuration.CharacterClasses.Where(c => c.CanGetCreated))
        {
            var character = new MUnique.OpenMU.Persistence.BasicModel.Character { CharacterClass = characterClass };
            var packet = SoloTidesTravelQuotePacket.Create(configuration, character)
                ?? throw new InvalidOperationException("No enabled campaign quote.");
            var length = BinaryPrimitives.ReadUInt16BigEndian(packet.AsSpan(1));
            var count = BinaryPrimitives.ReadUInt16LittleEndian(packet.AsSpan(6));
            Assert.That((packet[0], packet[3], packet[4], packet[5]), Is.EqualTo(((byte)0xC2, (byte)0xFA, (byte)1, (byte)1)));
            Assert.That(length, Is.EqualTo(packet.Length));
            Assert.That(count, Is.EqualTo(configuration.WarpList.Count));
            if (characterClass.Number == 0 && Environment.GetEnvironmentVariable("MU_SOLO_TRAVEL_QUOTE_FIXTURE") is { Length: > 0 } fixture)
            {
                await File.WriteAllBytesAsync(fixture, packet).ConfigureAwait(false);
            }

            foreach (var index in new[] { 34, 48 })
            {
                var warp = configuration.WarpList.Single(w => w.Index == index);
                var offset = Find(packet, count, index);
                var level = BinaryPrimitives.ReadUInt16LittleEndian(packet.AsSpan(offset + 2));
                var cost = BinaryPrimitives.ReadUInt32LittleEndian(packet.AsSpan(offset + 4));
                Assert.That(level, Is.EqualTo(character.GetEffectiveMoveLevelRequirement(warp.LevelRequirement)));
                Assert.That(cost, Is.EqualTo(warp.Costs).And.InRange(1, 56));
                if (characterClass.Number == 0)
                {
                    Assert.That(239, Is.LessThan(level));
                    Assert.That(240, Is.GreaterThanOrEqualTo(level));
                    Assert.That(280, Is.GreaterThanOrEqualTo(level));
                    TestContext.Progress.WriteLine($"SOLO_TIDES_WARP_QUOTE index={index} effective={level} zen={cost}");
                }
            }
        }
    }

    private static int Find(byte[] packet, int count, int index)
    {
        for (var row = 0; row < count; row++)
        {
            var offset = SoloTidesTravelQuotePacket.HeaderSize + (SoloTidesTravelQuotePacket.EntrySize * row);
            if (BinaryPrimitives.ReadUInt16LittleEndian(packet.AsSpan(offset)) == index)
            {
                return offset;
            }
        }

        throw new InvalidOperationException($"Missing quote for warp {index}");
    }
}
