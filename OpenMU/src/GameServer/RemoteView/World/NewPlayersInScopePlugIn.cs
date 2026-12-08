// <copyright file="NewPlayersInScopePlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Collect characters once. Wire-compatible rows precede all shop and guild annotations.
namespace MUnique.OpenMU.GameServer.RemoteView.World;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Guild;
using MUnique.OpenMU.GameLogic.Views.PlayerShop;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.RemoteView.Character;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// The default implementation of the <see cref="INewPlayersInScopePlugIn"/> which is forwarding everything to the game client with specific data packets.
/// </summary>
[PlugIn]
[Display(
    Name = nameof(PlugInResources.NewPlayersInScopePlugIn_Name),
    Description = nameof(PlugInResources.NewPlayersInScopePlugIn_Description),
    ResourceType = typeof(PlugInResources))]
[Guid("4cd64537-ae5f-4030-bca1-7fa30ebff6c6")]
[MinimumClient(5, 0, ClientLanguage.Invariant)]
public class NewPlayersInScopePlugIn : INewPlayersInScopePlugIn
{
    /// <summary>
    /// Initializes a new instance of the <see cref="NewPlayersInScopePlugIn"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public NewPlayersInScopePlugIn(RemotePlayer player) => this.Player = player;

    /// <summary>
    /// Gets the player of this view.
    /// </summary>
    protected RemotePlayer Player { get; }

    /// <inheritdoc/>
    public async ValueTask NewPlayersInScopeAsync(IEnumerable<Player> newPlayers, bool isSpawned = true)
    {
        if (this.Player.Connection is null || newPlayers is null)
        {
            return;
        }

        using var rows = ScopeScratch<CharacterScopeFrames.Row>.Rent();
        using var shops = ScopeScratch<Player>.Rent();
        using var guilds = ScopeScratch<Player>.Rent();
        using var snapshot = newPlayers is IReadOnlyList<Player> ? null : ScopeScratch<Player>.Rent();
        snapshot?.AddRange(newPlayers);
        var players = snapshot is null ? (IReadOnlyList<Player>)newPlayers : snapshot;
        for (int i = 0; i < players.Count; i++)
        {
            var player = players[i];
            if (player.SelectedCharacter is not { } character)
            {
                continue;
            }

            ushort skin = (ushort)(player.Attributes?[Stats.TransformationSkin] ?? 0);
            if (skin == 0 && this.GetType() != typeof(NewPlayersInScopePlugIn))
            {
                // Extended clients and external subclasses override the individual wire format.
                await CharacterScopeFrames.SendAsync(this.Player, rows, isSpawned).ConfigureAwait(false);
                rows.Clear();
                await this.SendCharacterAsync(player, isSpawned).ConfigureAwait(false);
            }
            else
            {
                rows.Add(new(player, character, skin, player.MagicEffectList.VisibleEffects));
            }

            if (player.ShopStorage?.StoreOpen == true)
            {
                shops.Add(player);
            }

            if (player.GuildStatus is not null)
            {
                guilds.Add(player);
            }
        }

        await CharacterScopeFrames.SendAsync(this.Player, rows, isSpawned).ConfigureAwait(false);
        if (shops.Count > 0)
        {
            await this.Player.InvokeAsync<IShowShopsOfPlayersPlugIn, ICollection<Player>>(
                shops, static (p, values) => p.ShowShopsOfPlayersAsync(values)).ConfigureAwait(false);
        }

        if (guilds.Count > 0)
        {
            await this.Player.InvokeAsync<IAssignPlayersToGuildPlugIn, ICollection<Player>>(
                guilds, static (p, values) => p.AssignPlayersToGuildAsync(values, true)).ConfigureAwait(false);
        }
    }

    /// <summary>Sends one ordinary character; alternative clients can keep their own wire layout.</summary>
    /// <param name="newPlayer">The visible player.</param>
    /// <param name="isSpawned">Whether this visibility change represents a spawn.</param>
    protected virtual async ValueTask SendCharacterAsync(Player newPlayer, bool isSpawned)
    {
        if (newPlayer.SelectedCharacter is not { } character)
        {
            return;
        }

        using var row = ScopeScratch<CharacterScopeFrames.Row>.Rent();
        row.Add(new(newPlayer, character, 0, newPlayer.MagicEffectList.VisibleEffects));
        await CharacterScopeFrames.SendAsync(this.Player, row, isSpawned).ConfigureAwait(false);
    }
}
