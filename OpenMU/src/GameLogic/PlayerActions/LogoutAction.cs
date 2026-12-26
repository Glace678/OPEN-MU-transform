// <copyright file="LogoutAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions;

using Microsoft.Extensions.Logging;
using MUnique.OpenMU.GameLogic.Views.Login;

/// <summary>
/// Action to log the player out of the game.
/// </summary>
public class LogoutAction
{
    /// <summary>
    /// Logs out the specified player.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="logoutType">Type of the logout.</param>
    public async ValueTask LogoutAsync(Player player, LogoutType logoutType)
    {
        if (!Enum.IsDefined(logoutType))
        {
            player.Logger.LogWarning("Rejected logout with undefined LogoutType {LogoutType}.", logoutType);
            return;
        }

        var currentState = player.PlayerState.CurrentState;
        if (currentState is null || currentState.IsDisconnectedOrFinished() || !IsInGameState(currentState))
        {
            player.Logger.LogWarning(
                "Ignored logout ({LogoutType}) outside in-game state ({CurrentState}).",
                logoutType,
                currentState);
            return;
        }

        await player.RemoveFromGameAsync().ConfigureAwait(false);

        if (logoutType is LogoutType.CloseGame or LogoutType.BackToServerSelection)
        {
            await player.InvokeViewPlugInAsync<ILogoutPlugIn>(p => p.LogoutAsync(logoutType)).ConfigureAwait(false);
            await player.DisconnectAsync().ConfigureAwait(false);
            return;
        }

        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.InvokeViewPlugInAsync<ILogoutPlugIn>(p => p.LogoutAsync(logoutType)).ConfigureAwait(false);
    }

    private static bool IsInGameState(State state)
    {
        return state == PlayerState.EnteredWorld
            || state == PlayerState.ChangingMap
            || state == PlayerState.Dead
            || state == PlayerState.NpcDialogOpened
            || state == PlayerState.PartyRequest
            || state == PlayerState.GuildRequest
            || state == PlayerState.TradeRequested
            || state == PlayerState.TradeOpened
            || state == PlayerState.TradeButtonPressed;
    }
}