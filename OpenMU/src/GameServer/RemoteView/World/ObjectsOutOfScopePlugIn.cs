// <copyright file="ObjectsOutOfScopePlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// C1 has room for 125 two-byte ids, not 255. Emit a valid empty frame for legacy direct callers.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using System.Linq;
using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// The default implementation of the <see cref="IObjectsOutOfScopePlugIn"/> which is forwarding everything to the game client with specific data packets.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.ObjectsOutOfScopePlugIn_Name),
    Description = nameof(PlugInResources.ObjectsOutOfScopePlugIn_Description), ResourceType = typeof(PlugInResources))]
[Guid("88cea9ce-c186-4fd0-b6cc-6466d8a7531c")]
public class ObjectsOutOfScopePlugIn : IObjectsOutOfScopePlugIn
{
    private readonly RemotePlayer _player;

    /// <summary>
    /// Initializes a new instance of the <see cref="ObjectsOutOfScopePlugIn"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public ObjectsOutOfScopePlugIn(RemotePlayer player) => this._player = player;

    /// <inheritdoc/>
    public ValueTask ObjectsOutOfScopeAsync(IEnumerable<IIdentifiable> objects)
    {
        if (this._player.Connection is not { } connection)
        {
            return ValueTask.CompletedTask;
        }

        var header = MapObjectOutOfScopeRef.GetRequiredSize(0);
        int limit = (byte.MaxValue - header) / MapObjectOutOfScopeRef.ObjectIdRef.Length;
        return ScopeFrames.ChunksAsync(connection, objects, limit, this._player, Write, emitEmpty: true);
    }

    private static int Write(IConnection connection, IReadOnlyList<IIdentifiable> values,
        int first, int count, RemotePlayer viewer)
    {
        int bytes = MapObjectOutOfScopeRef.GetRequiredSize(count);
        var frame = new MapObjectOutOfScopeRef(connection.Output.GetSpan(bytes)[..bytes]) { ObjectCount = (byte)count };
        for (int i = 0; i < count; i++)
        {
            var row = frame[i];
            row.Id = values[first + i].GetId(viewer);
        }

        return bytes;
    }
}
