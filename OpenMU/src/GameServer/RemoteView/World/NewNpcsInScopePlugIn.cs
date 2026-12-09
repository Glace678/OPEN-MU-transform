// <copyright file="NewNpcsInScopePlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Partition regular and summoned NPCs once; each batch respects its wire count and length.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// The default implementation of the <see cref="INewNpcsInScopePlugIn"/> which is forwarding everything to the game client with specific data packets.
/// </summary>
[PlugIn]
[Display(
    Name = nameof(PlugInResources.NewNpcsInScopePlugIn_Name),
    Description = nameof(PlugInResources.NewNpcsInScopePlugIn_Description),
    ResourceType = typeof(PlugInResources))]
[Guid("35449477-0fba-48cb-9371-f337433b0f9d")]
[MinimumClient(5, 0, ClientLanguage.Invariant)]
public class NewNpcsInScopePlugIn : INewNpcsInScopePlugIn
{
    private readonly RemotePlayer _player;

    /// <summary>
    /// Initializes a new instance of the <see cref="NewNpcsInScopePlugIn"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public NewNpcsInScopePlugIn(RemotePlayer player) => this._player = player;

    /// <inheritdoc/>
    public async ValueTask NewNpcsInScopeAsync(IEnumerable<NonPlayerCharacter> newObjects, bool isSpawned = true)
    {
        if (this._player.Connection is not { } connection || newObjects is null)
        {
            return;
        }

        using var npcs = ScopeScratch<NonPlayerCharacter>.Rent();
        using var summons = ScopeScratch<Summon>.Rent();
        using var snapshot = newObjects is IReadOnlyList<NonPlayerCharacter>
            ? null : ScopeScratch<NonPlayerCharacter>.Rent();
        snapshot?.AddRange(newObjects);
        var values = snapshot is null ? (IReadOnlyList<NonPlayerCharacter>)newObjects : snapshot;
        for (int i = 0; i < values.Count; i++)
        {
            var npc = values[i];
            if (npc is ISummonable { SummonedBy: not null } summon)
            {
                summons.Add(new(summon, (summon as IAttackable)?.MagicEffectList.VisibleEffects));
            }
            else
            {
                npcs.Add(npc);
            }
        }

        await ScopeFrames.ChunksAsync(connection, npcs, byte.MaxValue, isSpawned, WriteNpcs).ConfigureAwait(false);

        // Even a summon with the maximum effect count must fit in the two-byte packet length.
        int header = AddSummonedMonstersToScopeRef.GetRequiredSize(0, 0);
        int longest = AddSummonedMonstersToScopeRef.SummonedMonsterDataRef.GetRequiredSize(byte.MaxValue);
        int limit = Math.Min(byte.MaxValue, (ushort.MaxValue - header) / longest);
        await ScopeFrames.ChunksAsync(connection, summons, limit, isSpawned, WriteSummons).ConfigureAwait(false);
    }

    private static int WriteNpcs(
        IConnection connection,
        IReadOnlyList<NonPlayerCharacter> npcs,
        int first,
        int count,
        bool fresh)
    {
        int bytes = AddNpcsToScopeRef.GetRequiredSize(count);
        var span = connection.Output.GetSpan(bytes)[..bytes];
        span.Clear();
        var frame = new AddNpcsToScopeRef(span) { NpcCount = (byte)count };
        for (int i = 0; i < count; i++)
        {
            var npc = npcs[first + i];
            var target = npc is ISupportWalk { IsWalking: true } moving ? moving.WalkTarget : npc.Position;
            var row = frame[i];
            row.Id = (ushort)(npc.Id | (fresh ? 0x8000 : 0));
            row.TypeNumber = (ushort)(npc.Definition?.Number ?? 0);
            row.CurrentPositionX = npc.Position.X;
            row.CurrentPositionY = npc.Position.Y;
            row.TargetPositionX = target.X;
            row.TargetPositionY = target.Y;
            row.Rotation = npc.Rotation.ToPacketByte();
        }

        return bytes;
    }

    private static int WriteSummons(
        IConnection connection,
        IReadOnlyList<Summon> values,
        int first,
        int count,
        bool fresh)
    {
        int header = AddSummonedMonstersToScopeRef.GetRequiredSize(0, 0);
        int bytes = header;
        for (int i = 0; i < count; i++)
        {
            bytes += values[first + i].Size;
        }

        var span = connection.Output.GetSpan(bytes)[..bytes];
        span.Clear();
        _ = new AddSummonedMonstersToScopeRef(span) { MonsterCount = (byte)count };
        int offset = header;
        for (int i = 0; i < count; i++)
        {
            var value = values[first + i];
            value.Write(span[offset..], fresh);
            offset += value.Size;
        }

        return bytes;
    }

    private readonly record struct Summon(ISummonable Source, IList<MagicEffect>? Effects)
    {
        internal int Size => AddSummonedMonstersToScopeRef.SummonedMonsterDataRef.GetRequiredSize(this.Count);

        private int Count => Math.Min(byte.MaxValue, this.Effects?.Count ?? 0);

        internal void Write(Span<byte> bytes, bool fresh)
        {
            var source = this.Source;
            var target = source is ISupportWalk { IsWalking: true } moving ? moving.WalkTarget : source.Position;
            var row = new AddSummonedMonstersToScopeRef.SummonedMonsterDataRef(bytes);
            row.Id = (ushort)(source.Id | (fresh ? 0x8000 : 0));
            row.TypeNumber = (ushort)(source.Definition?.Number ?? 0);
            row.CurrentPositionX = source.Position.X;
            row.CurrentPositionY = source.Position.Y;
            row.TargetPositionX = target.X;
            row.TargetPositionY = target.Y;
            row.Rotation = source.Rotation.ToPacketByte();
            row.OwnerCharacterName = source.SummonedBy?.Name ?? string.Empty;
            row.EffectCount = (byte)this.Count;
            for (int i = 0; i < this.Count; i++)
            {
                var effect = row[i];
                effect.Id = (byte)this.Effects![i].Id;
            }
        }
    }
}
