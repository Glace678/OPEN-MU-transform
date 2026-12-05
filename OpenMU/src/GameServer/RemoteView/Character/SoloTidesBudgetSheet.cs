// <copyright file="SoloTidesBudgetSheet.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView.Character;

using System.Buffers.Binary;
using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.Network.PlugIns;

/// <summary>Solo-only sidecar to the extended Season 6 protocol. Never writes a client's BMD.</summary>
internal static partial class SoloTidesBudgetSheet
{
    internal const int SkillLimit = 650, Header = 12, SkillSize = 24, Batch = 32;
    private static readonly AttributeDefinition[] RequirementStats =
        [Stats.Level, Stats.TotalStrength, Stats.TotalAgility, Stats.TotalVitality, Stats.TotalEnergy, Stats.TotalLeadership];

    private static readonly ConditionalWeakTable<RemotePlayer, SemaphoreSlim> SkillTransfers = new();

    internal static bool Applies(RemotePlayer p) => p.Connection is not null && p.ClientVersion.Season == 106
        && p.ClientVersion.Episode >= 3 && p.ItemSerializer is ItemSerializerExtended && SoloTides.IsEnabled(p.GameContext.Configuration);

    internal static async ValueTask SendSkillsAsync(RemotePlayer p)
    {
        if (!Applies(p)) return;
        var gate = SkillTransfers.GetValue(p, static _ => new SemaphoreSlim(1, 1));
        await gate.WaitAsync().ConfigureAwait(false);
        try
        {
            if (!Applies(p) || p.SelectedCharacter is null || p.Attributes is null) return;
            var character = p.SelectedCharacter;
            var learned = p.SkillList?.Skills.Where(e => e.Skill is not null).ToLookup(e => e.Skill!.Number);
            var frames = CreateSkills(p.GameContext.Configuration.Skills, (skill, cost) =>
                p.GetRequiredValue(cost, learned?[skill.Number].FirstOrDefault())).ToArray();
            foreach (var packet in frames)
            {
                if (!ReferenceEquals(character, p.SelectedCharacter)) break;
                await SendAsync(p, packet).ConfigureAwait(false);
            }
        }
        finally
        {
            gate.Release();
        }
    }

    /// <summary>Send complete ordered rows. Offsets and totals allow atomic assembly below the game packet-size limit.</summary>
    internal static IEnumerable<byte[]> CreateSkills(IEnumerable<Skill> skills, Func<Skill, AttributeRequirement, int> cost)
    {
        var ordered = skills.Where(s => s.Number is >= 0 and < SkillLimit).OrderBy(s => s.Number).ToArray();
        if (ordered.Select(s => s.Number).Distinct().Count() != ordered.Length)
        {
            throw new InvalidOperationException("Ambiguous skill identity in SoloTides configuration.");
        }

        for (var offset = 0; offset < Math.Max(1, ordered.Length); offset += Batch)
        {
            var count = Math.Min(Batch, ordered.Length - offset);
            var packet = Start(2, ordered.Length, offset, count, count * SkillSize);
            var cursor = Header;
            for (var i = offset; i < offset + count; i++)
            {
                var skill = ordered[i];
                void Put(int value) { Write16(packet, cursor, value); cursor += 2; }
                Put(skill.Number);
                Put(skill.AttackDamage);
                Put(skill.ConsumeRequirements.Where(r => r.Attribute == Stats.CurrentMana).Sum(r => cost(skill, r)));
                Put(skill.ConsumeRequirements.Where(r => r.Attribute == Stats.CurrentAbility).Sum(r => cost(skill, r)));
                foreach (var attr in RequirementStats)
                {
                    Put(skill.Requirements.Where(r => r.Attribute == attr || (attr == Stats.Level && r.Attribute == Stats.TotalLevel))
                        .Select(r => r.MinimumValue).DefaultIfEmpty().Max());
                }

                BinaryPrimitives.WriteUInt32LittleEndian(packet.AsSpan(cursor),
                    (uint)Math.Clamp(1000L * skill.CooldownSeconds, 0L, int.MaxValue));
                cursor += 4;
            }

            yield return packet;
        }
    }

    private static byte[] Start(byte kind, int total, int offset, int count, int payloadSize)
    {
        var data = new byte[checked(Header + payloadSize)];
        data[0] = 0xC2;
        BinaryPrimitives.WriteUInt16BigEndian(data.AsSpan(1), checked((ushort)data.Length));
        data[3] = 0xFA; data[4] = kind; data[5] = 1;
        Write16(data, 6, total); Write16(data, 8, offset); Write16(data, 10, count);
        return data;
    }

    private static void Write16(byte[] data, int offset, int value) =>
        BinaryPrimitives.WriteUInt16LittleEndian(data.AsSpan(offset), ushort.CreateSaturating(value));

    private static async ValueTask SendAsync(RemotePlayer p, byte[] packet)
    {
        if (p.Connection is not { } connection) return;
        await MUnique.OpenMU.Network.ConnectionExtensions.SendAsync(connection, () =>
        {
            packet.AsSpan().CopyTo(connection.Output.GetSpan(packet.Length));
            return packet.Length;
        }).ConfigureAwait(false);
    }
}
