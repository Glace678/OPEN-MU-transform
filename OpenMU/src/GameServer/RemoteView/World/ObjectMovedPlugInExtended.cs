// <copyright file="ObjectMovedPlugInExtended.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView.World;

using System.Buffers;
using System.Runtime.InteropServices;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// The default implementation of the <see cref="IObjectMovedPlugIn"/> which is forwarding everything to the game client with specific data packets.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.ObjectMovedPlugInExtended_Name),
    Description = nameof(PlugInResources.ObjectMovedPlugInExtended_Description),
    ResourceType = typeof(PlugInResources))]
[Guid("a56b7400-e51d-4fd6-930b-479c14673719")]
[MinimumClient(106, 3, ClientLanguage.Invariant)]
public class ObjectMovedPlugInExtended : ObjectMovedPlugIn
{
    /// <summary>
    /// Initializes a new instance of the <see cref="ObjectMovedPlugInExtended"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public ObjectMovedPlugInExtended(RemotePlayer player)
        : base(player)
    {
    }

    /// <inheritdoc />
    protected override ValueTask SendWalkAsync(IConnection connection, ushort objectId, Point sourcePoint,
        Point targetPoint, Memory<Direction> steps, Direction rotation, int stepsLength)
        => connection.SendAsync(
            (this.GetWalkCode(), objectId, sourcePoint, targetPoint, steps, rotation, stepsLength),
            WriteWalk);

    private static int WriteWalk(
        IConnection connection,
        (byte Code, ushort ObjectId, Point SourcePoint, Point TargetPoint,
            Memory<Direction> Steps, Direction Rotation, int StepsLength) state)
    {
        var stepsSize = state.StepsLength == 0 ? 0 : (state.StepsLength / 2) + 2;
        var size = ObjectWalkedExtended.GetRequiredSize(stepsSize);
        var span = connection.Output.GetSpan(size)[..size];

        var walkPacket = new ObjectWalkedExtendedRef(span)
        {
            HeaderCode = state.Code,
            ObjectId = state.ObjectId,
            SourceX = state.SourcePoint.X,
            SourceY = state.SourcePoint.Y,
            TargetX = state.TargetPoint.X,
            TargetY = state.TargetPoint.Y,
            TargetRotation = state.Rotation.ToPacketByte(),
            StepCount = (byte)state.StepsLength,
        };

        SetStepData(walkPacket, state.Steps.Span[..state.StepsLength], stepsSize);
        return size;
    }

    private static void SetStepData(ObjectWalkedExtendedRef walkPacket, Span<Direction> steps, int stepsSize)
    {
        if (steps == default || walkPacket.StepCount == 0)
        {
            return;
        }

        walkPacket.StepData[0] = (byte)(steps[0].ToPacketByte() << 4 | stepsSize);
        for (int i = 0; i < stepsSize - 1; i += 2)
        {
            var index = 1 + (i / 2);
            var firstStep = steps[i].ToPacketByte();
            var secondStep = steps.Length > i + 1 ? steps[i + 1].ToPacketByte() : 0;
            walkPacket.StepData[index] = (byte)(firstStep << 4 | secondStep);
        }
    }
}
