// <copyright file="EnterMiniGameAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.MiniGames;

using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;
using MUnique.OpenMU.GameLogic.PlugIns.PeriodicTasks;
using MUnique.OpenMU.GameLogic.Views.Inventory;

/// <summary>
/// Player action which implements entering a mini game.
/// </summary>
public class EnterMiniGameAction
{
    private const int UndefinedTicketSlot = 0xFF;

    /// <summary>
    /// Tries to enter the mini game event of the specified type and level with the specified ticket item.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="miniGameType">The mini game type.</param>
    /// <param name="gameLevel">The mini game level.</param>
    /// <param name="gameTicketInventoryIndex">The inventory index of the ticket.</param>
    public async ValueTask TryEnterMiniGameAsync(
        Player player, MiniGameType miniGameType, int gameLevel, byte gameTicketInventoryIndex)
    {
        if (player.SelectedCharacter?.CharacterClass is null)
        {
            throw new InvalidOperationException("Character not selected or initialized.");
        }

        var definition = player.GameContext.Configuration.MiniGameDefinitions
            .FirstOrDefault(def => def.Type == miniGameType && def.GameLevel == gameLevel);
        if (definition is null)
        {
            await ShowFailureAsync(player, miniGameType, EnterResult.Failed).ConfigureAwait(false);
            return;
        }

        var result = CheckEligibility(player, definition, gameTicketInventoryIndex, out var ticket);
        if (result == EnterResult.Success)
        {
            result = await EnterIfOpenAsync(player, definition, ticket).ConfigureAwait(false);
        }

        if (result != EnterResult.Success)
        {
            await ShowFailureAsync(player, miniGameType, result).ConfigureAwait(false);
        }
    }

    private static ValueTask ShowFailureAsync(Player player, MiniGameType type, EnterResult result)
        => player.InvokeViewPlugInAsync<IShowMiniGameEnterResultPlugIn>(p => p.ShowResultAsync(type, result));

    private static EnterResult CheckEligibility(
        Player player, MiniGameDefinition definition, byte slot, out Item? ticket)
    {
        ticket = null;
        if (!player.IsAlive || !player.IsConnected || player.CurrentMiniGame is not null
            || MiniGameContext.IsDueling(player)
            || player.GuildWarContext is { State: GuildWarState.Started or GuildWarState.Requested })
        {
            return EnterResult.Failed;
        }

        var character = player.SelectedCharacter!;
        if (definition.RequiresMasterClass && character.CharacterClass?.IsMasterClass is not true)
        {
            return EnterResult.Failed;
        }

        var special = character.IsSpecialCharacter();
        var level = player.Attributes![Stats.Level];
        if (level < (special ? definition.MinimumSpecialCharacterLevel : definition.MinimumCharacterLevel))
        {
            return EnterResult.CharacterLevelTooLow;
        }

        if (level > (special ? definition.MaximumSpecialCharacterLevel : definition.MaximumCharacterLevel))
        {
            return EnterResult.CharacterLevelTooHigh;
        }

        if (!CheckTicketItem(definition, player, slot, out ticket))
        {
            return EnterResult.Failed;
        }

        if (Math.Max(definition.EntranceFee, 0) > player.Money)
        {
            return EnterResult.NotEnoughMoney;
        }

        return definition.ArePlayerKillersAllowedToEnter || character.State < HeroState.PlayerKiller1stStage
            ? EnterResult.Success : EnterResult.PlayerKillerCantEnter;
    }

    private static async ValueTask<EnterResult> EnterIfOpenAsync(
        Player player, MiniGameDefinition definition, Item? ticket)
    {
        if (definition.MapCreationPolicy == MiniGameMapCreationPolicy.Shared)
        {
            var scheduler = player.GameContext.PlugInManager.GetStrategy<MiniGameType, IPeriodicMiniGameStartPlugIn>(
                definition.Type);
            if (scheduler is not null
                && await scheduler.GetDurationUntilNextStartAsync(player.GameContext, definition).ConfigureAwait(false)
                    != TimeSpan.Zero)
            {
                return EnterResult.NotOpen;
            }
        }

        var entrance = definition.Entrance ?? throw new InvalidOperationException("Mini game has no entrance.");
        var match = await player.GameContext.GetMiniGameAsync(definition, player).ConfigureAwait(false);
        var bots = Bots.BotMiniGameHandler.SnapshotPartyBots(player);
        var result = await match.ReserveEntryAsync(player).ConfigureAwait(false);
        if (result != EnterResult.Success)
        {
            return result;
        }

        var committed = false;
        try
        {
            if (!await player.TryWarpToAsync(entrance).ConfigureAwait(false))
            {
                return EnterResult.Failed;
            }

            result = await match.CommitEntryAsync(player, ticket).ConfigureAwait(false);
            committed = result == EnterResult.Success;
        }
        finally
        {
            if (!committed)
            {
                await match.CancelEntryAsync(player).ConfigureAwait(false);
                await match.ReturnFromUncommittedWarpAsync(player).ConfigureAwait(false);
            }
        }

        if (committed)
        {
            await FinishEntryAsync(player, definition, ticket).ConfigureAwait(false);
            Bots.BotMiniGameHandler.BringPartyBotsAlong(player, bots, definition, match);
        }

        return result;
    }

    private static async ValueTask FinishEntryAsync(Player player, MiniGameDefinition definition, Item? ticket)
    {
        if (ticket is { Durability: 0 })
        {
            await player.DestroyInventoryItemAsync(ticket).ConfigureAwait(false);
        }
        else if (ticket is not null)
        {
            await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(p => p.ItemDurabilityChangedAsync(
                ticket, false)).ConfigureAwait(false);
        }

        if (definition.EntranceFee > 0)
        {
            await player.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync()).ConfigureAwait(false);
        }

        if (!definition.AllowParty && player.Party is { } party)
        {
            await party.KickMySelfAsync(player).ConfigureAwait(false);
        }

        if (player.ShopStorage?.StoreOpen == true)
        {
            await new CloseStoreAction().CloseStoreAsync(player).ConfigureAwait(false);
        }

        await player.RemoveSummonAsync().ConfigureAwait(false);
        await player.MagicEffectList.ClearEffectsAfterDeathAsync().ConfigureAwait(false);
    }

    private static bool CheckTicketItem(MiniGameDefinition definition, Player player, byte slot, out Item? ticket)
    {
        ticket = null;
        if (definition.TicketItem is not { } required)
        {
            return true;
        }

        if (slot != UndefinedTicketSlot)
        {
            ticket = player.Inventory?.GetItem(slot);
            if (MiniGameContext.IsUsableTicket(definition, ticket))
            {
                return true;
            }
        }

        ticket = player.Inventory?.FindItemsByDefinition(required)
            .FirstOrDefault(item => MiniGameContext.IsUsableTicket(definition, item));
        return ticket is not null;
    }
}
