// <copyright file="PartyResponseAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Party;

using MUnique.OpenMU.GameLogic;

/// <summary>
/// The party response action.
/// </summary>
public class PartyResponseAction
{
    /// <summary>
    /// Handles the response of the party request of <see cref="IPartyMember.LastPartyRequester"/>.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="accepted">if set to <c>true</c> the player accepted the party request of <see cref="IPartyMember.LastPartyRequester"/>.</param>
    public async ValueTask HandleResponseAsync(Player player, bool accepted)
    {
        if (player.PlayerState.CurrentState != PlayerState.PartyRequest)
        {
            player.LastPartyRequester = null;
            return;
        }

        var requester = player.LastPartyRequester;
        player.LastPartyRequester = null;
        await player.PlayerState.TryAdvanceToAsync(PlayerState.EnteredWorld).ConfigureAwait(false);

        if (requester is null || !accepted || player.Party is not null)
        {
            return;
        }

        if (player.CurrentMiniGame?.Definition.AllowParty is false)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.PartyNotPossibleDuringEvent))
                .ConfigureAwait(false);
            return;
        }

        if (!IsRequesterEligible(requester))
        {
            return;
        }

        if (requester.Party is { } existingParty)
        {
            if (!Equals(existingParty.PartyMaster, requester))
            {
                return;
            }

            await existingParty.AddAsync(player).ConfigureAwait(false);
            return;
        }

        var party = player.GameContext.PartyManager.CreateParty();
        if (!await party.AddAsync(requester).ConfigureAwait(false)
            || !await party.AddAsync(player).ConfigureAwait(false))
        {
            await party.DisposeAsync().ConfigureAwait(false);
        }
    }

    private static bool IsRequesterEligible(IPartyMember requester)
    {
        if (!requester.IsConnected)
        {
            return false;
        }

        if (requester is Player requesterPlayer)
        {
            return !requesterPlayer.IsDisposed
                && !requesterPlayer.IsDisposing
                && requesterPlayer.PlayerState.CurrentState == PlayerState.EnteredWorld;
        }

        return true;
    }
}