// <copyright file="ShowShopsOfPlayersPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Chunk post-scope metadata using a byte-sized record count.
namespace MUnique.OpenMU.GameServer.RemoteView.PlayerShop;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.PlayerShop;
using MUnique.OpenMU.GameServer.RemoteView.World;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// The default implementation of the <see cref="IShowShopsOfPlayersPlugIn"/> which is forwarding everything to the game client with specific data packets.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.ShowShopsOfPlayersPlugIn_Name),
    Description = nameof(PlugInResources.ShowShopsOfPlayersPlugIn_Description), ResourceType = typeof(PlugInResources))]
[Guid("619df3b3-6559-4336-975f-04a2f5867f38")]
public class ShowShopsOfPlayersPlugIn : IShowShopsOfPlayersPlugIn
{
    private readonly RemotePlayer _player;

    /// <summary>
    /// Initializes a new instance of the <see cref="ShowShopsOfPlayersPlugIn"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public ShowShopsOfPlayersPlugIn(RemotePlayer player) => this._player = player;

    /// <inheritdoc />
    public ValueTask ShowShopsOfPlayersAsync(ICollection<Player> playersWithShop)
    {
        return this._player.Connection is { } connection
            ? ScopeFrames.ChunksAsync(connection, playersWithShop, byte.MaxValue, this._player, Write, true)
            : ValueTask.CompletedTask;
    }

    private static int Write(IConnection connection, IReadOnlyList<Player> values, int first, int count,
        RemotePlayer viewer)
    {
        int bytes = PlayerShopsRef.GetRequiredSize(count);
        var span = connection.Output.GetSpan(bytes)[..bytes];
        span.Clear();
        var frame = new PlayerShopsRef(span) { ShopCount = (byte)count };
        for (int i = 0; i < count; i++)
        {
            var player = values[first + i];
            if (player.SelectedCharacter?.StoreName is not { } name || player.ShopStorage is null)
            {
                continue;
            }

            var row = frame[i];
            row.PlayerId = player.GetId(viewer);
            row.StoreName = name;
        }

        return bytes;
    }
}