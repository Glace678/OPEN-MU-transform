// <copyright file="TradeButtonAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Trade;

using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Trade;
using MUnique.OpenMU.Persistence;

/// <summary>
/// Action to change the trade button state.
/// </summary>
public class TradeButtonAction : BaseTradeAction
{
    /// <summary>
    /// Tries to change the trade button change to the new <paramref name="tradeButtonState"/>.
    /// </summary>
    /// <param name="trader">The trader.</param>
    /// <param name="tradeButtonState">The new state of the trade button.</param>
    public async ValueTask TradeButtonChangedAsync(ITrader trader, TradeButtonState tradeButtonState)
    {
        var participant = trader.TradingPartner;
        var executed = await TradeParticipants.TryRunAsync(
            trader,
            participant,
            () => this.ApplyAsync(trader, tradeButtonState, participant)).ConfigureAwait(false);
        if (!executed)
        {
            trader.Logger.LogWarning(
                "Rejected nested out-of-order trade button change ({State}) for {Trader}.",
                tradeButtonState,
                trader.Name);
            await trader.InvokeViewPlugInAsync<IChangeTradeButtonStatePlugIn>(
                p => p.ChangeTradeButtonStateAsync(TradeButtonState.Unchecked)).ConfigureAwait(false);
        }
    }

    private static bool CanCreditTradeMoney(ITrader trader, int incomingMoney)
    {
        if (incomingMoney < 0)
        {
            return false;
        }

        if (incomingMoney == 0 || trader is not Player player)
        {
            return true;
        }

        var maximumMoney = player.GameContext?.Configuration?.MaximumInventoryMoney ?? int.MaxValue;
        return (long)player.Money + incomingMoney <= maximumMoney;
    }

    private static async ValueTask RegisterWalletBalanceAsync(IContext itemContext, ITrader trader, int newMoney)
    {
        if (trader is not Player player || player.SelectedCharacter?.Inventory is not { } inventory)
        {
            return;
        }

        var storageId = inventory.GetId();
        if (storageId == Guid.Empty)
        {
            return;
        }

        // Register the wallet row on the trade context so it is persisted together with the traded
        // item transfer in the very next SaveChanges (same DB transaction).
        await itemContext.AttachMoneyBalanceAsync(storageId, newMoney).ConfigureAwait(false);
    }

    private static async ValueTask<bool> TryAddItemsOfTradingPartnerAsync(ITrader trader)
    {
        if (trader.TradingPartner?.TemporaryStorage?.Items.Any() ?? false)
        {
            return await trader.Inventory!.TryTakeAllAsync(trader.TradingPartner.TemporaryStorage!)
                .ConfigureAwait(false);
        }

        return true;
    }

    private static void MoveOwnership(
        IEnumerable<Item> items,
        ITrader source,
        ITrader destination,
        List<(Item, IContext)> detached,
        List<(Item, IContext)> attached)
    {
        foreach (var item in items)
        {
            if (source.PersistenceContext.Detach(item))
            {
                detached.Add((item, source.PersistenceContext));
            }

            destination.PersistenceContext.Attach(item);
            attached.Add((item, destination.PersistenceContext));
        }
    }

    private async ValueTask ApplyAsync(ITrader trader, TradeButtonState tradeButtonState, ITrader? participant)
    {
        if (!ReferenceEquals(trader.TradingPartner, participant))
        {
            return;
        }

        using var loggerScope = (trader as Player)?.Logger.BeginScope(this.GetType());
        if (trader.BackupInventory is null || trader.TradingPartner?.BackupInventory is null)
        {
            return;
        }

        var success = (tradeButtonState == TradeButtonState.Checked
            && await trader.PlayerState.TryAdvanceToAsync(PlayerState.TradeButtonPressed).ConfigureAwait(false))
                      || (tradeButtonState == TradeButtonState.Unchecked
                          && await trader.PlayerState.TryAdvanceToAsync(PlayerState.TradeOpened).ConfigureAwait(false));
        if (!success)
        {
            return;
        }

        var tradingPartner = trader.TradingPartner;

        if (trader.PlayerState.CurrentState == PlayerState.TradeButtonPressed
            && tradingPartner is not null
            && tradingPartner.PlayerState.CurrentState == PlayerState.TradeButtonPressed)
        {
            TradeResult result = await this.InternalFinishTradeAsync(trader, tradingPartner).ConfigureAwait(false);
            if (result != TradeResult.Success)
            {
                if (!ReferenceEquals(trader.TradingPartner, tradingPartner)
                    || !ReferenceEquals(tradingPartner.TradingPartner, trader))
                {
                    return;
                }

                await this.CancelTradeAsync(tradingPartner, false).ConfigureAwait(false);
                await this.CancelTradeAsync(trader, false).ConfigureAwait(false);
                (trader as Player)?.Logger.LogDebug(
                    $"Cancelled the trade because of unfinished state. trader: {trader.Name}, partner:{tradingPartner.Name}");
            }

            await trader.InvokeViewPlugInAsync<ITradeFinishedPlugIn>(
                p => p.TradeFinishedAsync(result)).ConfigureAwait(false);
            await tradingPartner.InvokeViewPlugInAsync<ITradeFinishedPlugIn>(
                p => p.TradeFinishedAsync(result)).ConfigureAwait(false);
        }
        else if (tradingPartner is not null)
        {
            await tradingPartner.InvokeViewPlugInAsync<IChangeTradeButtonStatePlugIn>(
                p => p.ChangeTradeButtonStateAsync(tradeButtonState)).ConfigureAwait(false);
        }
        else
        {
            // nothing to do.
        }
    }

    private async ValueTask<TradeResult> InternalFinishTradeAsync(ITrader trader, ITrader tradingPartner)
    {
        // Both traders can press "confirm" concurrently. Always acquire the two state-machine locks
        // in the same canonical (instance id) order.
        var first = trader.PlayerState.InstanceId <= tradingPartner.PlayerState.InstanceId ? trader : tradingPartner;
        var second = ReferenceEquals(first, trader) ? tradingPartner : trader;
        await using var firstContext = await first.PlayerState.TryBeginAdvanceToAsync(PlayerState.EnteredWorld)
            .ConfigureAwait(false);
        await using var secondContext = await second.PlayerState.TryBeginAdvanceToAsync(PlayerState.EnteredWorld)
            .ConfigureAwait(false);

        var context = ReferenceEquals(first, trader) ? firstContext : secondContext;
        var partnerContext = ReferenceEquals(first, trader) ? secondContext : firstContext;
        if (!context.Allowed || !partnerContext.Allowed
            || trader.PlayerState.CurrentState != PlayerState.TradeButtonPressed
            || tradingPartner.PlayerState.CurrentState != PlayerState.TradeButtonPressed
            || !ReferenceEquals(trader.TradingPartner, tradingPartner)
            || !ReferenceEquals(tradingPartner.TradingPartner, trader))
        {
            context.Allowed = false;
            partnerContext.Allowed = false;
            (trader as Player)?.Logger.LogDebug(
                $"Unexpected player states. {trader.Name}:{trader.PlayerState}, "
                + $"{tradingPartner.Name}:{tradingPartner.PlayerState}");
            return TradeResult.Cancelled;
        }

        var result = await this.SettleAsync(trader, tradingPartner).ConfigureAwait(false);
        context.Allowed = partnerContext.Allowed = result == TradeResult.Success;
        return result;
    }

    private async ValueTask<TradeResult> SettleAsync(ITrader trader, ITrader partner)
    {
        if (!CanCreditTradeMoney(trader, partner.TradingMoney) || !CanCreditTradeMoney(partner, trader.TradingMoney))
        {
            return TradeResult.Cancelled;
        }

        var offered = trader.TemporaryStorage!.Items.ToList();
        var received = partner.TemporaryStorage!.Items.ToList();
        var sellerBalance = checked(trader.Money + partner.TradingMoney);
        var buyerBalance = checked(partner.Money + trader.TradingMoney);
        var detached = new List<(Item Item, IContext Context)>();
        var attached = new List<(Item Item, IContext Context)>();
        var committed = false;
        try
        {
            using var ledger = trader.GameContext.PersistenceContextProvider.CreateNewTradeContext();
            this.AttachItemsToPersistenceContext(offered, ledger);
            this.AttachItemsToPersistenceContext(received, ledger);
            if (!await TryAddItemsOfTradingPartnerAsync(trader).ConfigureAwait(false)
                || !await TryAddItemsOfTradingPartnerAsync(partner).ConfigureAwait(false))
            {
                await this.SendMessageAsync(trader, nameof(PlayerMessage.InventoryFull)).ConfigureAwait(false);
                await this.SendMessageAsync(partner, nameof(PlayerMessage.InventoryFull)).ConfigureAwait(false);
                return TradeResult.FailedByFullInventory;
            }

            MoveOwnership(offered, trader, partner, detached, attached);
            MoveOwnership(received, partner, trader, detached, attached);
            await RegisterWalletBalanceAsync(ledger, trader, sellerBalance).ConfigureAwait(false);
            await RegisterWalletBalanceAsync(ledger, partner, buyerBalance).ConfigureAwait(false);
            committed = await ledger.SaveChangesAsync().ConfigureAwait(false);
            if (!committed)
            {
                await this.ReportFailedCommitAsync(trader, partner).ConfigureAwait(false);
                return TradeResult.Cancelled;
            }

            // Disarm disconnect rollback before calling views or plug-ins which may throw.
            trader.BackupInventory = null;
            partner.BackupInventory = null;
            trader.Money = sellerBalance;
            partner.Money = buyerBalance;
            this.ResetTradeState(trader);
            this.ResetTradeState(partner);
            await partner.InvokeViewPlugInAsync<IChangeTradeButtonStatePlugIn>(
                p => p.ChangeTradeButtonStateAsync(TradeButtonState.Checked)).ConfigureAwait(false);
            FinishedTrades.Add(1);
            this.CallPlugIn(offered, trader, partner);
            this.CallPlugIn(received, partner, trader);
            return TradeResult.Success;
        }
        catch (Exception error)
        {
            trader.Logger.LogError(error, "Trade settlement failed; committed={Committed}", committed);
            if (committed)
            {
                return TradeResult.Success;
            }

            await this.ReportFailedCommitAsync(trader, partner).ConfigureAwait(false);
            return TradeResult.Cancelled;
        }
        finally
        {
            if (!committed)
            {
                attached.ForEach(entry => entry.Context.Detach(entry.Item));
                detached.ForEach(entry => entry.Context.Attach(entry.Item));
            }
        }
    }

    private async ValueTask ReportFailedCommitAsync(ITrader a, ITrader b)
    {
        await this.SendMessageAsync(a, nameof(PlayerMessage.UnexpectedErrorDuringClosingTrade)).ConfigureAwait(false);
        await this.SendMessageAsync(b, nameof(PlayerMessage.UnexpectedErrorDuringClosingTrade)).ConfigureAwait(false);
    }

    private void CallPlugIn(IEnumerable<Item> items, ITrader source, ITrader target)
    {
        var point = target.GameContext.PlugInManager.GetPlugInPoint<IItemTradedToOtherPlayerPlugIn>();
        if (point is null)
        {
            return;
        }

        foreach (var item in items)
        {
            point.ItemTraded(source, target, item);
        }
    }

    private void AttachItemsToPersistenceContext(IEnumerable<Item> items, IContext itemContext)
    {
        foreach (var item in items)
        {
            itemContext.Attach(item);
        }
    }
}
