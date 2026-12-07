// <copyright file="DuelActions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Duel;

using Microsoft.Extensions.Logging;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;
using MUnique.OpenMU.GameLogic.Views.Duel;

/// <summary>
/// Actions regarding duels.
/// </summary>
public class DuelActions
{
    /// <summary>
    /// Handles a duel request.
    /// </summary>
    /// <param name="player">The player which sends the request.</param>
    /// <param name="target">The target player which receives the request.</param>
    public async ValueTask HandleDuelRequestAsync(Player player, Player target)
    {
        ArgumentNullException.ThrowIfNull(player);
        ArgumentNullException.ThrowIfNull(target);

        if (player.DuelRoom is not null)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.AlreadyInDuel)).ConfigureAwait(false);
            return;
        }

        if (target.DuelRoom is not null)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.OtherPlayerAlreadyInDuel)).ConfigureAwait(false);
            return;
        }

        if (!await CheckIfDuelCanBeStartedAsync(player, target).ConfigureAwait(false))
        {
            return;
        }

        if (await player.GameContext.DuelRoomManager.GetFreeDuelRoomAsync(player, target).ConfigureAwait(false) is not { } duelRoom)
        {
            await player.InvokeViewPlugInAsync<IShowDuelRequestResultPlugIn>(p => p.ShowDuelRequestResultAsync(
                DuelStartResult.FailedByNoFreeRoom, target)).ConfigureAwait(false);
            return;
        }

        duelRoom.State = DuelState.DuelRequested;
        player.DuelRoom = duelRoom;
        target.DuelRoom = duelRoom;

        await target.InvokeViewPlugInAsync<IShowDuelRequestPlugIn>(p => p.ShowDuelRequestAsync(player)).ConfigureAwait(false);
    }

    /// <summary>
    /// Handles the duel response.
    /// </summary>
    /// <param name="player">The player which responds to the request.</param>
    /// <param name="target">The target, which is the requester of the duel.</param>
    /// <param name="accepted">If set to <c>true</c> the duel request was accepted by the player.</param>
    public async ValueTask HandleDuelResponseAsync(Player player, Player target, bool accepted)
    {
        if (player.DuelRoom is not { } duelRoom)
        {
            player.Logger.LogWarning("Player {Player} sent a duel response without a room.", player.Name);
            return;
        }

        var admission = await ResolveAdmissionAsync(duelRoom, player, target, accepted).ConfigureAwait(false);
        if (admission is null)
        {
            return;
        }

        if (admission.Failure is { } failure)
        {
            await duelRoom.ResetAndDisposeAsync(failure).ConfigureAwait(false);
            return;
        }

        try
        {
            await duelRoom.Requester.WarpToAsync(admission.FirstGate!).ConfigureAwait(false);
            await duelRoom.Opponent.WarpToAsync(admission.SecondGate!).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogWarning(ex, "Could not move both participants to duel {Index}.", duelRoom.Index);
            await duelRoom.ResetAndDisposeAsync(DuelStartResult.FailedByError).ConfigureAwait(false);
            return;
        }

        _ = ObserveDuelAsync(duelRoom);
    }

    /// <summary>
    /// Handles the duel stop request of a player.
    /// </summary>
    /// <param name="player">The player which requests to stop the duel.</param>
    public async ValueTask HandleStopDuelRequestAsync(Player player)
    {
        var duelRoom = player.DuelRoom;
        if (duelRoom is null)
        {
            player.Logger.LogWarning($"Player {player.Name} sent request to stop the duel, but it has no duel active.");
            return;
        }

        if (duelRoom.State is DuelState.DuelFinished)
        {
            player.Logger.LogWarning($"Player {player.Name} sent request to stop the duel, but it is already finished.");
            return;
        }

        await duelRoom.CancelDuelAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Handles the duel channel join request asynchronous.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="requestedDuelIndex">Index of the requested duel.</param>
    /// <returns>The value task with the result.</returns>
    public async ValueTask HandleDuelChannelJoinRequestAsync(Player player, byte requestedDuelIndex)
    {
        var config = player.GameContext.Configuration.DuelConfiguration;

        if (config is null)
        {
            player.Logger.LogError("Duel configuration is not set.");
            return;
        }

        if (player.GameContext.DuelRoomManager.GetRoomByIndex(requestedDuelIndex) is not { } duelRoom)
        {
            player.Logger.LogWarning(
                $"Player {player.Name} tried to join duel channel with index {requestedDuelIndex}, but it doesn't exist.");
            return;
        }

        if (duelRoom.Spectators.Count >= config.MaximumSpectatorsPerDuelRoom)
        {
            player.Logger.LogWarning($"Player {player.Name} tried to join duel channel with index {requestedDuelIndex}, but it is full.");
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.DuelChannelIsFull)).ConfigureAwait(false);
            return;
        }

        // move to duel map
        var spectatorsGate = config.DuelAreas.FirstOrDefault(area => area.Index == requestedDuelIndex)?.SpectatorsGate;
        if (spectatorsGate is null)
        {
            player.Logger.LogError("Duel area with index {index} was not found or has missing spectators gate.", requestedDuelIndex);
            return;
        }

        if (!await duelRoom.TryAddSpectatorAsync(player).ConfigureAwait(false))
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.DuelChannelIsFull)).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Handles the duel channel quit request asynchronous.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <returns>The value task with the result.</returns>
    public async ValueTask HandleDuelChannelQuitRequestAsync(Player player)
    {
        if (player.DuelRoom is not { } duelRoom)
        {
            return;
        }

        if (duelRoom.IsDuelist(player))
        {
            // todo: log this attempt?
            return;
        }

        if (player.GameContext.Configuration.DuelConfiguration is not { } config)
        {
            return;
        }

        if (config.DuelAreas.FirstOrDefault(area => area.Index == duelRoom.Index) is not { } area)
        {
            return;
        }

        var isInDuelMap = area.SpectatorsGate?.Map == player.CurrentMap?.Definition;
        if (!isInDuelMap)
        {
            return;
        }

        if (config.Exit is { Map: not null } exitGate)
        {
            await player.WarpToAsync(exitGate).ConfigureAwait(false);
        }
        else
        {
            await player.WarpToSafezoneAsync().ConfigureAwait(false);
        }

        await duelRoom.RemoveSpectatorAsync(player).ConfigureAwait(false);
    }

    private static async ValueTask<DuelAdmission?> ResolveAdmissionAsync(
        DuelRoom room, Player opponent, Player requester, bool accepted)
    {
        using var state = await room.Lock.LockAsync().ConfigureAwait(false);
        if (opponent.DuelRoom != room || requester.DuelRoom != room || room.Requester != requester
            || room.State != DuelState.DuelRequested)
        {
            opponent.Logger.LogWarning(
                "Player {Player} sent an out-of-state duel response: {State}.",
                opponent.Name,
                room.State);
            return null;
        }

        if (!accepted)
        {
            room.State = DuelState.DuelRefused;
            return new(DuelStartResult.Refused, null, null);
        }

        var admission = await PrepareDuelAsync(room, opponent, requester).ConfigureAwait(false);
        room.State = admission.Failure is null ? DuelState.DuelAccepted : DuelState.DuelStartFailed;
        return admission;
    }

    private static async ValueTask<DuelAdmission> PrepareDuelAsync(DuelRoom room, Player opponent, Player requester)
    {
        if (!await CheckIfDuelCanBeStartedAsync(opponent, requester).ConfigureAwait(false))
        {
            return new(DuelStartResult.FailedByError, null, null);
        }

        var config = opponent.GameContext.Configuration.DuelConfiguration;
        var arena = config?.DuelAreas.FirstOrDefault(area => area.Index == room.Index);
        if (config is null || arena?.FirstPlayerGate is not { } first || arena.SecondPlayerGate is not { } second)
        {
            opponent.Logger.LogError("Duel {Index} is missing its configuration or entry gates.", room.Index);
            return new(DuelStartResult.FailedByError, null, null);
        }

        if (!TryChargeEntranceFee(opponent, requester, config.EntranceFee))
        {
            return new(DuelStartResult.FailedByNotEnoughMoney, null, null);
        }

        return new(null, first, second);
    }

    private static bool TryChargeEntranceFee(Player opponent, Player requester, int fee)
    {
        if (fee <= 0)
        {
            return true;
        }

        if (!opponent.TryRemoveMoney(fee))
        {
            return false;
        }

        if (requester.TryRemoveMoney(fee))
        {
            return true;
        }

        opponent.TryAddMoney(fee);
        return false;
    }

    private static async Task ObserveDuelAsync(DuelRoom room)
    {
        try
        {
            await room.RunDuelAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            room.Requester.Logger.LogError(ex, "Duel {Index} stopped during terminal cleanup.", room.Index);
        }
    }

    private static async ValueTask<bool> CheckIfDuelCanBeStartedAsync(Player player, Player target)
    {
        if (player == target)
        {
            player.Logger.LogError("Player requested a duel with himself.");
            return false;
        }

        if (player.SelectedCharacter is not { } selectedCharacter)
        {
            player.Logger.LogError("Player requested a duel while not selecting a character.");
            return false;
        }

        if (target.SelectedCharacter is not { } targetCharacter)
        {
            // target logged out in the mean time.
            return false;
        }

        if (player.CurrentMap != target.CurrentMap)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.DuelRequestMustBeOnSameMap)).ConfigureAwait(false);
            return false;
        }

        if (player.CurrentMiniGame is not null)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NoDuelDuringMiniGame)).ConfigureAwait(false);
            return false;
        }

        if (selectedCharacter.State >= HeroState.PlayerKiller2ndStage)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NoDuelWhileBeingPlayerKiller)).ConfigureAwait(false);
            return false;
        }

        if (targetCharacter.State >= HeroState.PlayerKiller2ndStage)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NoDuelWithPlayerKiller)).ConfigureAwait(false);
            return false;
        }

        if (player.GuildWarContext?.State is GuildWarState.Requested or GuildWarState.Started
            || target.GuildWarContext?.State is GuildWarState.Requested or GuildWarState.Started)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NoDuelDuringGuildWar)).ConfigureAwait(false);
            return false;
        }

        if (player.IsAnySelfDefenseActive()
            || target.IsAnySelfDefenseActive())
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NoDuelDuringSelfDefense)).ConfigureAwait(false);
            return false;
        }

        if (player.OpenedNpc is not null
            || target.OpenedNpc is not null)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NoDuelWithOpenedNpcDialog)).ConfigureAwait(false);
            return false;
        }

        if (player.PlayerState.CurrentState != PlayerState.EnteredWorld
            || target.PlayerState.CurrentState != PlayerState.EnteredWorld)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NoDuelWithWrongState)).ConfigureAwait(false);
            return false;
        }

        var duelConfig = player.GameContext.Configuration.DuelConfiguration;
        if (player.Level < duelConfig?.MinimumCharacterLevel || target.Level < duelConfig?.MinimumCharacterLevel)
        {
            await player.InvokeViewPlugInAsync<IShowDuelRequestResultPlugIn>(p => p.ShowDuelRequestResultAsync(
                DuelStartResult.FailedByTooLowLevel, target)).ConfigureAwait(false);
            return false;
        }

        if (player.Money < duelConfig?.EntranceFee || target.Money < duelConfig?.EntranceFee)
        {
            await player.InvokeViewPlugInAsync<IShowDuelRequestResultPlugIn>(p => p.ShowDuelRequestResultAsync(
                DuelStartResult.FailedByNotEnoughMoney, target)).ConfigureAwait(false);
            return false;
        }

        return true;
    }

    private sealed record DuelAdmission(DuelStartResult? Failure, ExitGate? FirstGate, ExitGate? SecondGate);
}
