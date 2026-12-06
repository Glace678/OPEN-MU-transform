// <copyright file="DroppedItemsDisappearedPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Use the byte-sized count without re-enumerating or chunk-copying ids.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// The default implementation of the <see cref="IDroppedItemsDisappearedPlugIn"/> which is forwarding everything to the game client with specific data packets.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.DroppedItemsDisappearedPlugIn_Name),
    Description = nameof(PlugInResources.DroppedItemsDisappearedPlugIn_Description),
    ResourceType = typeof(PlugInResources))]
[Guid("ecd14e95-33be-44f7-bb9b-1429a57a7a94")]
public class DroppedItemsDisappearedPlugIn : IDroppedItemsDisappearedPlugIn
{
    private readonly RemotePlayer _player;

    /// <summary>
    /// Initializes a new instance of the <see cref="DroppedItemsDisappearedPlugIn"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public DroppedItemsDisappearedPlugIn(RemotePlayer player) => this._player = player;

    /// <inheritdoc/>
    public ValueTask DroppedItemsDisappearedAsync(IEnumerable<ushort> disappearedItemIds)
    {
        return this._player.Connection is { } connection
            ? ScopeFrames.ChunksAsync(connection, disappearedItemIds, byte.MaxValue, false, Write, emitEmpty: true)
            : ValueTask.CompletedTask;
    }

    private static int Write(IConnection connection, IReadOnlyList<ushort> values, int first, int count, bool unused)
    {
        int bytes = ItemDropRemovedRef.GetRequiredSize(count);
        var frame = new ItemDropRemovedRef(connection.Output.GetSpan(bytes)[..bytes]) { ItemCount = (byte)count };
        for (int i = 0; i < count; i++)
        {
            var row = frame[i];
            row.Id = values[first + i];
        }

        return bytes;
    }
}
