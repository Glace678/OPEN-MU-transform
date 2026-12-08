// <copyright file="TradeAcceptAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Trade;

using MUnique.OpenMU.GameLogic.Views.Trade;

/// <summary>
/// Action to accept the trade.
/// </summary>
public class TradeAcceptAction : BaseTradeAction
{
    /// <summary>
    /// Handles the trade request answer.
    /// </summary>
    /// <param name="tradeAccepter">The trader which answers the trade request.</param>
    /// <param name="accept">Indicates if the trader accepted the trade request.</param>
    public async ValueTask HandleTradeAcceptAsync(ITrader tradeAccepter, bool accept)
    {
        var participant = tradeAccepter.TradingPartner;
        var executed = await TradeParticipants.TryRunAsync(
            tradeAccepter,
            participant,
            () => this.ApplyAsync(tradeAccepter, accept, participant)).ConfigureAwait(false);
        if (executed)
        {
            return;
        }

        if (!accept)
        {
            PlayerPersistence.DeferAfterRelease(() => this.HandleTradeAcceptAsync(tradeAccepter, false));
            return;
        }

        tradeAccepter.Logger.LogWarning(
            "Rejected nested out-of-order trade accept for {Accepter}; declining after outer scope release.",
            tradeAccepter.Name);
        PlayerPersistence.DeferAfterRelease(() => this.HandleTradeAcceptAsync(tradeAccepter, false));
    }

    /// <summary>
    /// Opens the trade.
    /// </summary>
    /// <param name="trader">Trader for which the trade should be opened.</param>
    internal async ValueTask OpenTradeAsync(ITrader trader)
    {
        // first make sure that all items which could be transferred are already present in the database
        if (!await trader.SaveProgressAsync().ConfigureAwait(false))
        {
            throw new InvalidOperationException("The pre-trade inventory could not be saved.");
        }

        trader.BackupInventory = new BackupItemStorage(trader.Inventory!.ItemStorage) { Money = trader.Money };
        trader.TradingMoney = 0;
        await trader.InvokeViewPlugInAsync<IShowTradeRequestAnswerPlugIn>(
            p => p.ShowTradeRequestAnswerAsync(true)).ConfigureAwait(false);
    }

    private static async ValueTask NotifyTradeDeclinedAsync(ITrader first, ITrader second)
    {
        await first.InvokeViewPlugInAsync<IShowTradeRequestAnswerPlugIn>(
            p => p.ShowTradeRequestAnswerAsync(false)).ConfigureAwait(false);
        await second.InvokeViewPlugInAsync<IShowTradeRequestAnswerPlugIn>(
            p => p.ShowTradeRequestAnswerAsync(false)).ConfigureAwait(false);
    }

    private async ValueTask ApplyAsync(ITrader tradeAccepter, bool accept, ITrader? participant)
    {
        if (!ReferenceEquals(tradeAccepter.TradingPartner, participant))
        {
            return;
        }

        var tradePartner = tradeAccepter.TradingPartner;
        if (!accept || tradePartner is null)
        {
            await this.DeclineRequestAsync(tradeAccepter, tradePartner).ConfigureAwait(false);
            return;
        }

        if (!await tradeAccepter.PlayerState.TryAdvanceToAsync(PlayerState.TradeOpened).ConfigureAwait(false)
            || !await tradePartner.PlayerState.TryAdvanceToAsync(PlayerState.TradeOpened).ConfigureAwait(false))
        {
            await this.CancelTradeAsync(tradeAccepter).ConfigureAwait(false);
            await this.CancelTradeAsync(tradePartner).ConfigureAwait(false);
            await NotifyTradeDeclinedAsync(tradePartner, tradeAccepter).ConfigureAwait(false);
            return;
        }

        try
        {
            await this.OpenTradeAsync(tradeAccepter).ConfigureAwait(false);
            await this.OpenTradeAsync(tradePartner).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            tradeAccepter.Logger.LogError(
                ex,
                "Error while opening a trade between {tradeAccepter} and {tradePartner}",
                tradeAccepter,
                tradePartner);
            await this.CancelTradeAsync(tradeAccepter).ConfigureAwait(false);
            await this.CancelTradeAsync(tradePartner).ConfigureAwait(false);
        }
    }

    private async ValueTask DeclineRequestAsync(ITrader tradeAccepter, ITrader? tradePartner)
    {
        if (tradePartner is not null)
        {
            await this.CancelTradeAsync(tradePartner).ConfigureAwait(false);
            await tradePartner.InvokeViewPlugInAsync<IShowTradeRequestAnswerPlugIn>(
                p => p.ShowTradeRequestAnswerAsync(false)).ConfigureAwait(false);
        }

        await this.CancelTradeAsync(tradeAccepter).ConfigureAwait(false);
        await tradeAccepter.InvokeViewPlugInAsync<IShowTradeRequestAnswerPlugIn>(
            p => p.ShowTradeRequestAnswerAsync(false)).ConfigureAwait(false);
    }
}
