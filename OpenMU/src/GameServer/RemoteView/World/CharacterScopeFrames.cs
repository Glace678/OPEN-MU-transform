// <copyright file="CharacterScopeFrames.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Season 6 variable-length records are written in one linear pass, without rescanning earlier effect counts.
// Transformed and normal records use different opcodes; keep adjacent wire-compatible runs in input order.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameServer.RemoteView.Character;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;

internal static class CharacterScopeFrames
{
    private const int HeaderBytes = 5;
    private const int StandardAppearanceBytes = 18;

    internal static async ValueTask SendAsync(RemotePlayer viewer, IReadOnlyList<Row> rows, bool fresh)
    {
        if (viewer.Connection is not { Connected: true } connection || rows.Count == 0)
        {
            return;
        }

        int appearanceSize = viewer.AppearanceSerializer.NeededSpace;
        int first = 0;
        while (first < rows.Count)
        {
            int count = 0;
            int bytes = HeaderBytes;
            bool transformed = rows[first].Skin != 0;
            // The extended transformed opcode only defines one custom-width record for legacy clients.
            int limit = transformed && appearanceSize != StandardAppearanceBytes ? 1 : byte.MaxValue;
            while (count < limit && first + count < rows.Count)
            {
                var row = rows[first + count];
                int size = row.Size(appearanceSize);
                if ((row.Skin != 0) != transformed || bytes + size > ushort.MaxValue)
                {
                    break;
                }

                bytes += size;
                count++;
            }

            if (count == 0)
            {
                throw new InvalidOperationException("A character record exceeds the two-byte frame length.");
            }

            await ScopeFrames.SendAsync(connection, rows, first, count, (viewer, fresh, bytes, transformed), Write)
                .ConfigureAwait(false);
            first += count;
        }
    }

    private static int Write(
        IConnection connection,
        IReadOnlyList<Row> rows,
        int first,
        int count,
        (RemotePlayer Viewer, bool Fresh, int Bytes, bool Transformed) state)
    {
        var frame = connection.Output.GetSpan(state.Bytes)[..state.Bytes];
        frame.Clear();
        if (state.Transformed)
        {
            _ = new AddTransformedCharactersToScopeRef(frame) { CharacterCount = (byte)count };
        }
        else
        {
            _ = new AddCharactersToScopeRef(frame) { CharacterCount = (byte)count };
        }

        int offset = HeaderBytes;
        for (int i = 0; i < count; i++)
        {
            var row = rows[first + i];
            int length = row.Size(state.Viewer.AppearanceSerializer.NeededSpace);
            var bytes = frame.Slice(offset, length);
            if (state.Transformed)
            {
                WriteTransformed(bytes, row, state.Viewer, state.Fresh);
            }
            else
            {
                WriteStandard(bytes, row, state.Viewer, state.Fresh);
            }

            offset += length;
        }

        return offset;
    }

    private static void WriteStandard(Span<byte> bytes, Row row, RemotePlayer viewer, bool fresh)
    {
        var block = new AddCharactersToScopeRef.CharacterDataRef(bytes);
        var p = row.Source;
        var target = p.IsWalking ? p.WalkTarget : p.Position;
        block.Id = (ushort)(p.GetId(viewer) | (fresh ? 0x8000 : 0));
        block.CurrentPositionX = p.Position.X;
        block.CurrentPositionY = p.Position.Y;
        block.TargetPositionX = target.X;
        block.TargetPositionY = target.Y;
        block.Name = row.Character.Name;
        block.Rotation = p.Rotation.ToPacketByte();
        block.HeroState = row.Character.State.Convert();
        viewer.AppearanceSerializer.WriteAppearanceData(block.Appearance, p.AppearanceData, true);
        block.EffectCount = (byte)row.EffectCount;
        for (int i = 0; i < row.EffectCount; i++)
        {
            var effect = block[i];
            effect.Id = (byte)row.Effects[i].Id;
        }
    }

    private static void WriteTransformed(Span<byte> bytes, Row row, RemotePlayer viewer, bool fresh)
    {
        var block = new AddTransformedCharactersToScopeRef.CharacterDataRef(bytes);
        var p = row.Source;
        var target = p.IsWalking ? p.WalkTarget : p.Position;
        block.Id = (ushort)(p.GetId(viewer) | (fresh ? 0x8000 : 0));
        block.CurrentPositionX = p.Position.X;
        block.CurrentPositionY = p.Position.Y;
        block.TargetPositionX = target.X;
        block.TargetPositionY = target.Y;
        block.Name = row.Character.Name;
        block.Rotation = p.Rotation.ToPacketByte();
        block.HeroState = row.Character.State.Convert();
        block.Skin = row.Skin;
        var appearanceBytes = viewer.AppearanceSerializer.NeededSpace;
        var tail = bytes[^(appearanceBytes + 1 + row.EffectCount)..];
        viewer.AppearanceSerializer.WriteAppearanceData(tail[..appearanceBytes], p.AppearanceData, true);
        tail[appearanceBytes] = (byte)row.EffectCount;
        for (int i = 0; i < row.EffectCount; i++)
        {
            tail[appearanceBytes + 1 + i] = (byte)row.Effects[i].Id;
        }
    }

    internal readonly record struct Row(
        Player Source,
        DataModel.Entities.Character Character,
        ushort Skin,
        IList<MagicEffect> Effects)
    {
        internal int EffectCount => Math.Min(byte.MaxValue, this.Effects.Count);

        internal int Size(int appearanceBytes) => this.Skin == 0
            ? AddCharactersToScopeRef.CharacterDataRef.GetRequiredSize(this.EffectCount)
            : AddTransformedCharactersToScopeRef.CharacterDataRef.GetRequiredSize(this.EffectCount)
                + appearanceBytes - StandardAppearanceBytes;
    }
}
