// <copyright file="SoloTidesTravelQuotePacket.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView.Character;

using System.Buffers.Binary;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using Character = MUnique.OpenMU.DataModel.Entities.Character;

/// <summary>Versioned authoritative travel rules for the extended Season 6 local campaign only.</summary>
internal static class SoloTidesTravelQuotePacket
{
    internal const byte Code = 0xFA;
    internal const byte Subtype = 1;
    internal const byte Version = 1;
    internal const int HeaderSize = 8;
    internal const int EntrySize = 8;
    internal const int MaximumEntries = 256;

    /// <summary>Quotes the actual effective class requirement and Zen cost used by WarpAction.</summary>
    internal static byte[]? Create(GameConfiguration configuration, Character character)
    {
        if (!SoloTides.IsEnabled(configuration))
        {
            return null;
        }

        var entries = configuration.WarpList
            // WarpHandler selects the first match for a wire index. Retain the same rule.
            .Where(w => w.Index is >= 0 and <= ushort.MaxValue)
            .DistinctBy(w => w.Index)
            .Where(w => w.Gate?.Map is not null && w.LevelRequirement is >= 0 and <= ushort.MaxValue && w.Costs >= 0)
            .OrderBy(w => w.Index)
            .Take(MaximumEntries)
            .ToArray();
        var buffer = new byte[HeaderSize + (entries.Length * EntrySize)];
        buffer[0] = 0xC2;
        BinaryPrimitives.WriteUInt16BigEndian(buffer.AsSpan(1), (ushort)buffer.Length);
        buffer[3] = Code;
        buffer[4] = Subtype;
        buffer[5] = Version;
        BinaryPrimitives.WriteUInt16LittleEndian(buffer.AsSpan(6), (ushort)entries.Length);
        var offset = HeaderSize;
        foreach (var warp in entries)
        {
            BinaryPrimitives.WriteUInt16LittleEndian(buffer.AsSpan(offset), (ushort)warp.Index);
            BinaryPrimitives.WriteUInt16LittleEndian(buffer.AsSpan(offset + 2),
                (ushort)Math.Clamp(character.GetEffectiveMoveLevelRequirement(warp.LevelRequirement), 0, ushort.MaxValue));
            BinaryPrimitives.WriteUInt32LittleEndian(buffer.AsSpan(offset + 4), (uint)warp.Costs);
            offset += EntrySize;
        }

        return buffer;
    }
}
