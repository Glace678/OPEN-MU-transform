// The receiver crosses one eight-tile bucket boundary. The oracle checks every record byte, not just frame counts.
namespace MUnique.OpenMU.Tests;

using System.Buffers.Binary;
using System.Text;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.GameServer.RemoteView.Character;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

[TestFixture]
public sealed class ScopeWireContractTests
{
    [Test]
    public async Task SeasonSixBucketStepPacksWholeRecordsAsync()
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(15, 40), true);
        var target = new Point(24, 40);
        var people = new List<RemotePlayer>();
        var monsters = new List<Monster>();
        var drops = new List<DroppedItem>();
        for (int i = 0; i < 8; i++)
        {
            var (player, _) = await scene.PlayerAsync(target);
            people.Add(player);
        }

        people[0].GuildStatus = new(965, GuildPosition.NormalMember);
        people[1].ShopStorage!.StoreOpen = true;
        people[1].SelectedCharacter!.StoreName = "scope shop";
        for (int i = 0; i < 25; i++)
        {
            monsters.Add(await scene.MonsterAsync(target));
        }

        for (int i = 0; i < 10; i++)
        {
            var item = new Basic.Item { Definition = new Basic.ItemDefinition { Number = (short)i, Group = 2 } };
            var drop = new DroppedItem(item, target, scene.Map, viewer);
            await scene.Map.AddAsync(drop);
            drops.Add(drop);
        }

        sink.Take();
        await scene.Map.MoveAsync(viewer, new(16, 40), new AsyncLock(), MoveType.Instant);
        var frames = Split(sink.Take());
        bool baseline = Environment.GetEnvironmentVariable("OPENMU_FANOUT_BASELINE") == "1";
        TestContext.Progress.WriteLine("WIRE " + string.Join(" ", frames.Where(f => f[0] == 0xC2)
            .GroupBy(f => f[3]).Select(g => $"{g.Key:X2}:{g.Count()}")));
        CheckRows(frames, AddCharactersToScopeRef.Code, 36, people.Select(Character), baseline ? 8 : 1);
        CheckRows(frames, AddNpcsToScopeRef.Code, 10, monsters.Select(Npc), 1);
        CheckRows(frames, ItemsDroppedRef.Code, 16, drops.Select(Drop), 1);
        var guild = frames.Single(f => f[3] == AssignCharacterToGuildRef.Code);
        var shop = frames.Single(f => f[3] == PlayerShopsRef.Code && f[4] == PlayerShopsRef.SubCode);
        Assert.That(guild.Length, Is.EqualTo(AssignCharacterToGuildRef.GetRequiredSize(1)));
        Assert.That(shop.Length, Is.EqualTo(PlayerShopsRef.GetRequiredSize(1)));
        Assert.That(new AssignCharacterToGuildRef(guild)[0].GuildId, Is.EqualTo(965));
        Assert.That(new PlayerShopsRef(shop)[0].StoreName, Is.EqualTo("scope shop"));
        int characterFrames = baseline ? 8 : 1;
        TestContext.Progress.WriteLine($"Scope frames: characters={characterFrames}, NPCs=1, drops=1, guild=1, shop=1");
    }

    internal static List<byte[]> Split(byte[] bytes)
    {
        var frames = new List<byte[]>();
        for (int start = 0; start < bytes.Length;)
        {
            int size = bytes[start] == 0xC1
                ? bytes[start + 1]
                : BinaryPrimitives.ReadUInt16BigEndian(bytes.AsSpan(start + 1));
            Assert.That(size, Is.InRange(3, bytes.Length - start));
            frames.Add(bytes.AsSpan(start, size).ToArray());
            start += size;
        }

        return frames;
    }

    private static void CheckRows(List<byte[]> frames, byte code, int width, IEnumerable<byte[]> expected, int packets)
    {
        var match = frames.Where(f => f[0] == 0xC2 && f[3] == code).ToList();
        Assert.That(match, Has.Count.EqualTo(packets), $"opcode {code:X2}");
        var actual = new List<string>();
        foreach (var frame in match)
        {
            Assert.That(frame.Length, Is.EqualTo(5 + width * frame[4]));
            for (int i = 0; i < frame[4]; i++)
            {
                actual.Add(Convert.ToHexString(frame, 5 + width * i, width));
            }
        }

        Assert.That(actual, Is.EquivalentTo(expected.Select(x => Convert.ToHexString(x))));
    }

    private static byte[] Character(RemotePlayer p)
    {
        var row = new byte[36];
        BinaryPrimitives.WriteUInt16BigEndian(row, p.Id);
        row[2] = row[32] = p.Position.X;
        row[3] = row[33] = p.Position.Y;
        new AppearanceSerializer().WriteAppearanceData(row.AsSpan(4, 18), p.AppearanceData, false);
        Encoding.ASCII.GetBytes(p.Name, row.AsSpan(22, 10));
        row[34] = (byte)((p.Rotation.ToPacketByte() << 4) | (byte)p.SelectedCharacter!.State.Convert());
        return row;
    }

    private static byte[] Npc(Monster m)
    {
        var row = new byte[10];
        BinaryPrimitives.WriteUInt16BigEndian(row, m.Id);
        BinaryPrimitives.WriteUInt16BigEndian(row.AsSpan(2), (ushort)m.Definition.Number);
        row[4] = row[6] = m.Position.X;
        row[5] = row[7] = m.Position.Y;
        row[8] = (byte)(m.Rotation.ToPacketByte() << 4);
        return row;
    }

    private static byte[] Drop(DroppedItem d)
    {
        var row = new byte[16];
        BinaryPrimitives.WriteUInt16BigEndian(row, d.Id);
        row[2] = d.Position.X;
        row[3] = d.Position.Y;
        new ItemSerializer().SerializeItem(row.AsSpan(4), d.Item);
        return row;
    }
}
