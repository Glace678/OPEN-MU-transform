// <copyright file="ShowDroppedItemsPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Split before the byte count or C2 length overflows; derive the transmitted length from actual item data.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// The default implementation of the <see cref="IShowDroppedItemsPlugIn"/> which is forwarding everything to the game client with specific data packets.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.ShowDroppedItemsPlugIn_Name),
    Description = nameof(PlugInResources.ShowDroppedItemsPlugIn_Description), ResourceType = typeof(PlugInResources))]
[Guid("f89308c3-5fe7-46e2-adfc-85a56ba23233")]
public class ShowDroppedItemsPlugIn : IShowDroppedItemsPlugIn
{
    private readonly RemotePlayer _player;

    /// <summary>
    /// Initializes a new instance of the <see cref="ShowDroppedItemsPlugIn"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public ShowDroppedItemsPlugIn(RemotePlayer player) => this._player = player;

    /// <inheritdoc/>
    public ValueTask ShowDroppedItemsAsync(IEnumerable<DroppedItem> droppedItems, bool freshDrops)
    {
        if (this._player.Connection is not { } connection)
        {
            return ValueTask.CompletedTask;
        }

        var serializer = this._player.ItemSerializer;
        int header = ItemsDroppedRef.GetRequiredSize(0, 0);
        int record = ItemsDroppedRef.DroppedItemRef.GetRequiredSize(serializer.NeededSpace);
        int limit = Math.Min(byte.MaxValue, (ushort.MaxValue - header) / record);
        return ScopeFrames.ChunksAsync(connection, droppedItems, limit, (serializer, freshDrops), Write, true);
    }

    private static int Write(IConnection connection, IReadOnlyList<DroppedItem> items, int first, int count,
        (IItemSerializer Serializer, bool Fresh) state)
    {
        int width = ItemsDroppedRef.DroppedItemRef.GetRequiredSize(state.Serializer.NeededSpace);
        int capacity = ItemsDroppedRef.GetRequiredSize(count, width);
        var span = connection.Output.GetSpan(capacity)[..capacity];
        span.Clear();
        _ = new ItemsDroppedRef(span) { ItemCount = (byte)count };
        int offset = ItemsDroppedRef.GetRequiredSize(0, 0);
        for (int i = 0; i < count; i++)
        {
            var item = items[first + i];
            var row = new ItemsDroppedRef.DroppedItemRef(span[offset..]);
            row.Id = item.Id;
            row.IsFreshDrop = state.Fresh;
            row.PositionX = item.Position.X;
            row.PositionY = item.Position.Y;
            int written = state.Serializer.SerializeItem(row.ItemData, item.Item);
            offset += ItemsDroppedRef.DroppedItemRef.GetRequiredSize(written);
        }

        span[..offset].SetPacketSize();
        return offset;
    }
}
