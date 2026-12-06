// <copyright file="NewPlayersInScopeExtendedPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Extended clients accept individual character frames with a 27-byte appearance and one effect-count byte.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.RemoteView.Character;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// The extended implementation of the <see cref="INewPlayersInScopePlugIn"/> which is forwarding everything to the game client with specific data packets.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.NewPlayersInScopeExtendedPlugIn_Name),
    Description = nameof(PlugInResources.NewPlayersInScopeExtendedPlugIn_Description),
    ResourceType = typeof(PlugInResources))]
[Guid("83E30752-501E-4A40-9698-9A5097825C30")]
[MinimumClient(106, 3, ClientLanguage.Invariant)]
public class NewPlayersInScopeExtendedPlugIn : NewPlayersInScopePlugIn, INewPlayersInScopePlugIn
{
    /// <summary>
    /// Initializes a new instance of the <see cref="NewPlayersInScopeExtendedPlugIn"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public NewPlayersInScopeExtendedPlugIn(RemotePlayer player)
        : base(player)
    {
    }

    /// <inheritdoc />
    protected override async ValueTask SendCharacterAsync(Player newPlayer, bool isSpawned)
    {
        var connection = this.Player.Connection;
        if (connection is null)
        {
            return;
        }

        var selectedCharacter = newPlayer.SelectedCharacter;
        if (selectedCharacter is null)
        {
            return;
        }

        int Write()
        {
            var appearanceSerializer = this.Player.AppearanceSerializer;
            var activeEffects = newPlayer.MagicEffectList.VisibleEffects;
            int count = Math.Min(byte.MaxValue, activeEffects.Count);
            int payloadSize = appearanceSerializer.NeededSpace + count + 1;
            int requiredSize = AddCharacterToScopeExtendedRef.GetRequiredSize(payloadSize);

            var span = connection.Output.GetSpan(requiredSize)[..requiredSize];
            var packet = new AddCharacterToScopeExtendedRef(span);

            packet.Id = newPlayer.GetId(this.Player);
            if (isSpawned)
            {
                packet.Id |= 0x8000;
            }

            packet.CurrentPositionX = newPlayer.Position.X;
            packet.CurrentPositionY = newPlayer.Position.Y;

            packet.Name = selectedCharacter.Name;
            if (newPlayer.IsWalking)
            {
                packet.TargetPositionX = newPlayer.WalkTarget.X;
                packet.TargetPositionY = newPlayer.WalkTarget.Y;
            }
            else
            {
                packet.TargetPositionX = newPlayer.Position.X;
                packet.TargetPositionY = newPlayer.Position.Y;
            }

            packet.Rotation = newPlayer.Rotation.ToPacketByte();
            packet.HeroState = selectedCharacter.State.Convert();
            packet.AttackSpeed = (ushort)(newPlayer.Attributes?[Stats.AttackSpeed] ?? 0);
            packet.MagicSpeed = (ushort)(newPlayer.Attributes?[Stats.MagicSpeed] ?? 0);

            appearanceSerializer.WriteAppearanceData(packet.AppearanceAndEffects, newPlayer.AppearanceData, true);

            var effectsStartIndex = appearanceSerializer.NeededSpace;
            packet.AppearanceAndEffects[effectsStartIndex] = (byte)count;
            for (int e = 0; e < count; ++e)
            {
                packet.AppearanceAndEffects[effectsStartIndex + 1 + e] = (byte)activeEffects[e].Id;
            }

            return span.Length;
        }

        await connection.SendAsync(Write).ConfigureAwait(false);
    }
}