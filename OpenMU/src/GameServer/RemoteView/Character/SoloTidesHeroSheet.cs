// <copyright file="SoloTidesHeroSheet.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView.Character;

using System.Buffers.Binary;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Actual current stats and unmitigated PvE ranges. No estimate of target mitigation or crit RNG.</summary>
internal static partial class SoloTidesBudgetSheet
{
    internal static async ValueTask SendHeroAsync(RemotePlayer p)
    {
        if (!Applies(p) || p.Attributes is null || p.SelectedCharacter is null) return;
        await SendAsync(p, CreateHero(p)).ConfigureAwait(false);
    }

    /// <summary>Capture the same stat system used by the live selected character.</summary>
    internal static byte[] CreateHero(Player p)
    {
        var a = p.Attributes ?? throw new InvalidOperationException("No selected character.");
        var ranges = p.GetSoloTidesPanelRanges();
        int[] fields = [p.Level, (int)a[Stats.TotalStrength], (int)a[Stats.TotalAgility], (int)a[Stats.TotalVitality],
            (int)a[Stats.TotalEnergy], (int)a[Stats.TotalLeadership], ranges.PhysMin, ranges.PhysMax, ranges.MagicMin, ranges.MagicMax,
            ranges.CurseMin, ranges.CurseMax, (int)a[Stats.DefensePvm], (int)a[Stats.AttackRatePvm], (int)a[Stats.DefenseRatePvm]];
        var packet = Start(4, 1, 0, 1, fields.Length * 4);
        for (var i = 0; i < fields.Length; ++i)
            BinaryPrimitives.WriteInt32LittleEndian(packet.AsSpan(Header + i * 4), Math.Max(0, fields[i]));
        return packet;
    }
}
