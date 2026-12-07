// <copyright file="DuelRoom.Spectators.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Manage duel spectator admission and observer snapshots.
// Entry points: Spectator add/remove and spawn-gate resolution.
// Collaborators: Player state, arena warps and spectator view plugins.
// Invariant: Publication and room liveness are checked under the same state lock.

namespace MUnique.OpenMU.GameLogic;

using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.GameLogic.Views.Duel;

/// <content>
/// Contains this class's focused domain operations.
/// </content>
public sealed partial class DuelRoom
{
    /// <summary>
    /// Removes a spectator, then sends notifications outside the state lock.
    /// </summary>
    /// <param name="spectator">The spectator to remove.</param>
    public async ValueTask RemoveSpectatorAsync(Player spectator)
    {
        Player[] remaining;
        lock (this._stateSync)
        {
            if (!this._spectators.Contains(spectator))
            {
                return;
            }

            remaining = this._spectators.Where(player => player != spectator).ToArray();
            Volatile.Write(ref this._spectators, remaining);
            if (ReferenceEquals(spectator.DuelRoom, this))
            {
                spectator.DuelRoom = null;
            }
        }

        foreach (var player in remaining)
        {
            await player.InvokeViewPlugInAsync<IDuelSpectatorRemovedPlugIn>(
                p => p.SpectatorRemovedAsync(spectator)).ConfigureAwait(false);
        }

        await spectator.InvokeViewPlugInAsync<IDuelEndedPlugIn>(p => p.DuelEndedAsync()).ConfigureAwait(false);
        await spectator.RemoveInvisibleEffectAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Gets the spawn gate for a participant or spectator.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <returns>The arena entry gate.</returns>
    public ExitGate? GetSpawnGate(Player player)
    {
        if (this.Opponent == player)
        {
            return this.Area.SecondPlayerGate;
        }

        return this.Requester == player ? this.Area.FirstPlayerGate : this.Area.SpectatorsGate;
    }

    /// <summary>
    /// Attempts to admit and warp a spectator.
    /// </summary>
    /// <param name="player">The player to add.</param>
    /// <returns>Whether admission succeeded.</returns>
    public async ValueTask<bool> TryAddSpectatorAsync(Player player)
    {
        if (this.Area.SpectatorsGate is not { } gate || this.TryReserveSpectator(player) is not { } existing)
        {
            return false;
        }

        try
        {
            await player.AddInvisibleEffectAsync().ConfigureAwait(false);
            if (!await player.TryWarpToAsync(gate).ConfigureAwait(false))
            {
                await this.RemoveSpectatorAsync(player).ConfigureAwait(false);
                return false;
            }
        }
        catch
        {
            await this.RemoveSpectatorAsync(player).ConfigureAwait(false);
            throw;
        }

        if (!Volatile.Read(ref this._spectators).Contains(player) || IsTerminal(this.State))
        {
            await this.RemoveSpectatorAsync(player).ConfigureAwait(false);
            if (player.DuelRoom is null)
            {
                await player.RemoveInvisibleEffectAsync().ConfigureAwait(false);
                await player.WarpToSafezoneAsync().ConfigureAwait(false);
            }

            return false;
        }

        await this.NotifySpectatorAddedAsync(player, existing).ConfigureAwait(false);
        return true;
    }

    private Player[]? TryReserveSpectator(Player player)
    {
        lock (this._stateSync)
        {
            if (player.DuelRoom is not null || this._spectators.Length >= this._maximumSpectators
                || this.State is not (DuelState.DuelAccepted or DuelState.DuelStarted))
            {
                return null;
            }

            var existing = this._spectators;
            Volatile.Write(ref this._spectators, [.. existing, player]);
            player.DuelRoom = this;
            return existing;
        }
    }

    private async ValueTask NotifySpectatorAddedAsync(Player player, Player[] existing)
    {
        await player.InvokeViewPlugInAsync<IInitializeDuelPlugIn>(p => p.InitializeDuelAsync(this))
            .ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<IDuelHealthUpdatePlugIn>(p => p.UpdateHealthAsync(this))
            .ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<IShowDuelScoreUpdatePlugIn>(p => p.UpdateScoreAsync(this))
            .ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<IDuelSpectatorListUpdatePlugIn>(p => p.UpdateSpectatorListAsync(existing))
            .ConfigureAwait(false);

        for (var i = existing.Length - 1; i >= 0; i--)
        {
            await existing[i].InvokeViewPlugInAsync<IDuelSpectatorAddedPlugIn>(p => p.SpectatorAddedAsync(player))
                .ConfigureAwait(false);
        }
    }

    private async ValueTask MovePlayersToExitAsync(IEnumerable<Player> players)
    {
        var exit = this.Requester.GameContext.Configuration.DuelConfiguration?.Exit;
        var arena = this.Area.FirstPlayerGate?.Map?.Number;
        foreach (var player in players)
        {
            try
            {
                await this.ExitArenaAsync(player, exit, arena).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                player.Logger.LogError(ex, "Unexpected error when moving player away from duel arena.");
            }
        }
    }

    private async ValueTask ExitArenaAsync(Player player, ExitGate? exit, int? arena)
    {
        var isSpectator = !this.IsDuelist(player);
        if (isSpectator && ReferenceEquals(player.DuelRoom, this))
        {
            await player.RemoveInvisibleEffectAsync().ConfigureAwait(false);
        }

        if (arena is null || player.CurrentMap?.MapId != arena || !ReferenceEquals(player.DuelRoom, this))
        {
            return;
        }

        if (isSpectator && exit is not null)
        {
            await player.WarpToAsync(exit).ConfigureAwait(false);
        }
        else
        {
            await player.WarpToSafezoneAsync().ConfigureAwait(false);
        }
    }
}
