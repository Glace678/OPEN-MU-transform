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
/// The extended implementation of the <see cref="INewPlayersInScopePlugIn"/> which is forwarding
/// everything to the game client with specific data packets.
/// </summary>
[PlugIn]
[Display(
    Name = nameof(PlugInResources.NewPlayersInScopeExtendedPlugIn_Name),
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
    protected override ValueTask SendCharacterAsync(Player newPlayer, bool isSpawned)
    {
        if (this.Player.Connection is not { Connected: true } connection
            || newPlayer.SelectedCharacter is not { } character)
        {
            return ValueTask.CompletedTask;
        }

        return ScopeFrames.SendAsync(connection, (this.Player, newPlayer, character, isSpawned), Write);
    }

    private static int Write(
        IConnection connection,
        (RemotePlayer Viewer, Player Source, DataModel.Entities.Character Character, bool Fresh) state)
    {
        var player = state.Source;
        var serializer = state.Viewer.AppearanceSerializer;
        var effects = player.MagicEffectList.VisibleEffects;
        int count = Math.Min(byte.MaxValue, effects.Count);
        int size = AddCharacterToScopeExtendedRef.GetRequiredSize(serializer.NeededSpace + count + 1);
        var span = connection.Output.GetSpan(size)[..size];
        span.Clear();
        var packet = new AddCharacterToScopeExtendedRef(span);
        var target = player.IsWalking ? player.WalkTarget : player.Position;
        packet.Id = (ushort)(player.GetId(state.Viewer) | (state.Fresh ? 0x8000 : 0));
        packet.CurrentPositionX = player.Position.X;
        packet.CurrentPositionY = player.Position.Y;
        packet.Name = state.Character.Name;
        packet.TargetPositionX = target.X;
        packet.TargetPositionY = target.Y;
        packet.Rotation = player.Rotation.ToPacketByte();
        packet.HeroState = state.Character.State.Convert();
        packet.AttackSpeed = (ushort)(player.Attributes?[Stats.AttackSpeed] ?? 0);
        packet.MagicSpeed = (ushort)(player.Attributes?[Stats.MagicSpeed] ?? 0);
        var tail = packet.AppearanceAndEffects;
        serializer.WriteAppearanceData(tail, player.AppearanceData, true);
        tail[serializer.NeededSpace] = (byte)count;
        for (int i = 0; i < count; i++)
        {
            tail[serializer.NeededSpace + 1 + i] = (byte)effects[i].Id;
        }

        return size;
    }
}
