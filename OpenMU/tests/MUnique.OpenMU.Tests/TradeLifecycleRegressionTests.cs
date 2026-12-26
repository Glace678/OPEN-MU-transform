// <copyright file="TradeLifecycleRegressionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.Views.Login;
using MUnique.OpenMU.GameLogic.Views.Trade;

/// <summary>
/// Regression tests verifying trade cancellation on player death and cleanup of
/// pending or stranded trade state on disconnect and logout.
/// </summary>
[TestFixture]
public class TradeLifecycleRegressionTests
{
    /// <summary>
    /// Killing a player during <see cref="PlayerState.TradeOpened"/> with offered items and Zen
    /// cancels the trade, restores inventory and Zen, clears trade fields, and notifies both clients.
    /// </summary>
    [Test]
    public async Task DeathDuringTradeOpenedCancelsTradeAndRestoresItemsAndZenAsync()
    {
        var victim = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var partner = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        victim.Money = 1_000;
        partner.Money = 500;

        var victimItem = CreateItem();
        var partnerItem = CreateItem();
        await victim.Inventory!.AddItemAsync(20, victimItem).ConfigureAwait(false);
        await partner.Inventory!.AddItemAsync(20, partnerItem).ConfigureAwait(false);

        await OpenTradeAsync(victim, partner).ConfigureAwait(false);

        var moveItemAction = new MoveItemAction();
        await moveItemAction.MoveItemAsync(victim, 20, Storages.Inventory, 0, Storages.Trade).ConfigureAwait(false);
        await moveItemAction.MoveItemAsync(partner, 20, Storages.Inventory, 0, Storages.Trade).ConfigureAwait(false);

        var tradeMoneyAction = new TradeMoneyAction();
        await tradeMoneyAction.TradeMoneyAsync(victim, 400).ConfigureAwait(false);
        await tradeMoneyAction.TradeMoneyAsync(partner, 200).ConfigureAwait(false);

        Assert.That(victim.Money, Is.EqualTo(600));
        Assert.That(victim.TradingMoney, Is.EqualTo(400));
        Assert.That(victim.TemporaryStorage!.Items, Has.Some.SameAs(victimItem));

        await victim.KillInstantlyAsync().ConfigureAwait(false);
        victim.ClearRespawnAfterDeathToken();

        Assert.That(victim.PlayerState.CurrentState, Is.EqualTo(PlayerState.Dead));
        Assert.That(partner.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(victim.BackupInventory, Is.Null);
        Assert.That(partner.BackupInventory, Is.Null);
        Assert.That(victim.TradingPartner, Is.Null);
        Assert.That(partner.TradingPartner, Is.Null);
        Assert.That(victim.TradingMoney, Is.EqualTo(0));
        Assert.That(partner.TradingMoney, Is.EqualTo(0));
        Assert.That(victim.Money, Is.EqualTo(1_000));
        Assert.That(partner.Money, Is.EqualTo(500));
        Assert.That(victim.TemporaryStorage.Items, Is.Empty);
        Assert.That(partner.TemporaryStorage!.Items, Is.Empty);
        Assert.That(victim.Inventory.ItemStorage.Items, Has.Some.SameAs(victimItem));
        Assert.That(partner.Inventory.ItemStorage.Items, Has.Some.SameAs(partnerItem));

        Mock.Get(victim.ViewPlugIns.GetPlugIn<ITradeFinishedPlugIn>()!)
            .Verify(v => v.TradeFinishedAsync(TradeResult.Cancelled), Times.Once);
        Mock.Get(partner.ViewPlugIns.GetPlugIn<ITradeFinishedPlugIn>()!)
            .Verify(v => v.TradeFinishedAsync(TradeResult.Cancelled), Times.Once);
    }

    /// <summary>
    /// Killing a player during <see cref="PlayerState.TradeRequested"/> declines the request so the
    /// partner returns to <see cref="PlayerState.EnteredWorld"/> without a dangling partner reference.
    /// </summary>
    [Test]
    public async Task DeathDuringTradeRequestedDeclinesRequestForPartnerAsync()
    {
        var requester = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var target = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var requested = await new TradeRequestAction().RequestTradeAsync(requester, target).ConfigureAwait(false);
        Assert.That(requested, Is.True);

        await target.KillInstantlyAsync().ConfigureAwait(false);
        target.ClearRespawnAfterDeathToken();

        Assert.That(target.PlayerState.CurrentState, Is.EqualTo(PlayerState.Dead));
        Assert.That(requester.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(requester.TradingPartner, Is.Null);
        Assert.That(target.TradingPartner, Is.Null);
        Mock.Get(requester.ViewPlugIns.GetPlugIn<IShowTradeRequestAnswerPlugIn>()!)
            .Verify(v => v.ShowTradeRequestAnswerAsync(false), Times.Once);
    }

    /// <summary>
    /// Disconnecting a player while in <see cref="PlayerState.TradeRequested"/> returns the requester
    /// to <see cref="PlayerState.EnteredWorld"/> with a cleared partner and declined answer notification.
    /// </summary>
    [Test]
    public async Task DisconnectDuringTradeRequestedReleasesRequesterAsync()
    {
        var requester = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var target = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var requested = await new TradeRequestAction().RequestTradeAsync(requester, target).ConfigureAwait(false);
        Assert.That(requested, Is.True);
        Assert.That(requester.PlayerState.CurrentState, Is.EqualTo(PlayerState.TradeRequested));
        Assert.That(target.PlayerState.CurrentState, Is.EqualTo(PlayerState.TradeRequested));

        await target.DisconnectAsync().ConfigureAwait(false);

        Assert.That(requester.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(requester.TradingPartner, Is.Null);
        Assert.That(target.TradingPartner, Is.Null);
        Mock.Get(requester.ViewPlugIns.GetPlugIn<IShowTradeRequestAnswerPlugIn>()!)
            .Verify(v => v.ShowTradeRequestAnswerAsync(false), Times.Once);
    }

    /// <summary>
    /// Logging out a player while in <see cref="PlayerState.TradeRequested"/> returns the requester
    /// to <see cref="PlayerState.EnteredWorld"/> with a cleared partner and declined answer notification.
    /// </summary>
    /// <param name="logoutType">The logout mode to test.</param>
    [TestCase(LogoutType.BackToCharacterSelection)]
    [TestCase(LogoutType.CloseGame)]
    public async Task LogoutDuringTradeRequestedReleasesRequesterAsync(LogoutType logoutType)
    {
        var requester = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var target = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var requested = await new TradeRequestAction().RequestTradeAsync(requester, target).ConfigureAwait(false);
        Assert.That(requested, Is.True);

        var logoutAction = new LogoutAction();
        await logoutAction.LogoutAsync(target, logoutType).ConfigureAwait(false);

        Assert.That(requester.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(requester.TradingPartner, Is.Null);
        Assert.That(target.TradingPartner, Is.Null);
        Mock.Get(requester.ViewPlugIns.GetPlugIn<IShowTradeRequestAnswerPlugIn>()!)
            .Verify(v => v.ShowTradeRequestAnswerAsync(false), Times.Once);
    }

    /// <summary>
    /// Defensive cancellation restores <see cref="ITrader.BackupInventory"/>, <see cref="ITrader.Money"/>,
    /// and clears <see cref="ITrader.TemporaryStorage"/> even if the trader is already in
    /// <see cref="PlayerState.EnteredWorld"/> with stranded trade fields.
    /// </summary>
    [Test]
    public async Task CancelTradeRestoresStrandedTradeStateWhenAlreadyEnteredWorldAsync()
    {
        var trader = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var partner = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        trader.Money = 2_000;

        var offeredItem = CreateItem();
        await trader.Inventory!.AddItemAsync(20, offeredItem).ConfigureAwait(false);
        await OpenTradeAsync(trader, partner).ConfigureAwait(false);

        var moveItemAction = new MoveItemAction();
        await moveItemAction.MoveItemAsync(trader, 20, Storages.Inventory, 0, Storages.Trade).ConfigureAwait(false);
        await new TradeMoneyAction().TradeMoneyAsync(trader, 750).ConfigureAwait(false);

        // Simulate a trader that already returned to EnteredWorld while trade fields remained stranded.
        Assert.That(await trader.PlayerState.TryAdvanceToAsync(PlayerState.EnteredWorld).ConfigureAwait(false), Is.True);
        Assert.That(trader.BackupInventory, Is.Not.Null);
        Assert.That(trader.TradingPartner, Is.SameAs(partner));
        Assert.That(trader.Money, Is.EqualTo(1_250));

        await new TradeCancelAction().CancelTradeAsync(partner).ConfigureAwait(false);

        Assert.That(trader.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(partner.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(trader.BackupInventory, Is.Null);
        Assert.That(trader.TradingPartner, Is.Null);
        Assert.That(trader.TradingMoney, Is.EqualTo(0));
        Assert.That(trader.Money, Is.EqualTo(2_000));
        Assert.That(trader.TemporaryStorage!.Items, Is.Empty);
        Assert.That(trader.Inventory.ItemStorage.Items, Has.Some.SameAs(offeredItem));
    }

    /// <summary>
    /// A PvP kill executed under a higher-<c>InstanceId</c> attacker's persistence scope cancels
    /// a lower-<c>InstanceId</c> victim's active trade or trade request without violating persistence lock order.
    /// </summary>
    /// <param name="tradeOpened">Whether the trade is already opened (<c>true</c>) or pending request (<c>false</c>).</param>
    [TestCase(true)]
    [TestCase(false)]
    public async Task PvpKillUnderHigherInstanceIdPersistenceLockCancelsLowerIdTradeAsync(bool tradeOpened)
    {
        var victim = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var partner = await PlayerTestHelper.CreatePlayerAsync(victim.GameContext).ConfigureAwait(false);
        var attacker = await PlayerTestHelper.CreatePlayerAsync(victim.GameContext).ConfigureAwait(false);
        Assert.That(victim.PlayerState.InstanceId, Is.LessThan(attacker.PlayerState.InstanceId));
        Assert.That(partner.PlayerState.InstanceId, Is.LessThan(attacker.PlayerState.InstanceId));

        var victimDied = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        victim.Died += (_, _) => victimDied.TrySetResult();

        victim.Attributes![Stats.CurrentHealth] = 100;
        victim.Money = 1_000;
        var victimItem = CreateItem();
        await victim.Inventory!.AddItemAsync(20, victimItem).ConfigureAwait(false);

        if (tradeOpened)
        {
            await OpenTradeAsync(victim, partner).ConfigureAwait(false);
            await new MoveItemAction().MoveItemAsync(victim, 20, Storages.Inventory, 0, Storages.Trade)
                .ConfigureAwait(false);
            await new TradeMoneyAction().TradeMoneyAsync(victim, 400).ConfigureAwait(false);
        }
        else
        {
            var requested = await new TradeRequestAction().RequestTradeAsync(victim, partner).ConfigureAwait(false);
            Assert.That(requested, Is.True);
        }

        await attacker.RunPersistenceExclusiveAsync(
            () => victim.ApplyPoisonDamageAsync(attacker, 10_000)).ConfigureAwait(false);
        await victimDied.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        victim.ClearRespawnAfterDeathToken();

        Assert.That(victim.PlayerState.CurrentState, Is.EqualTo(PlayerState.Dead));
        Assert.That(partner.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(victim.TradingPartner, Is.Null);
        Assert.That(partner.TradingPartner, Is.Null);
        Assert.That(victim.BackupInventory, Is.Null);
        Assert.That(victim.Money, Is.EqualTo(1_000));
        Assert.That(victim.Inventory.ItemStorage.Items, Has.Some.SameAs(victimItem));
    }

    /// <summary>
    /// A higher-<c>InstanceId</c> trading partner killing its lower-<c>InstanceId</c> partner while holding
    /// only its own persistence lock cancels the trade and completes death without lock-order errors.
    /// </summary>
    /// <param name="tradeOpened">Whether the trade is already opened (<c>true</c>) or pending request (<c>false</c>).</param>
    [TestCase(true)]
    [TestCase(false)]
    public async Task TradingPartnerKillUnderHigherInstanceIdPersistenceLockCancelsTradeAsync(bool tradeOpened)
    {
        var victim = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var partner = await PlayerTestHelper.CreatePlayerAsync(victim.GameContext).ConfigureAwait(false);
        Assert.That(victim.PlayerState.InstanceId, Is.LessThan(partner.PlayerState.InstanceId));

        var victimDied = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        victim.Died += (_, _) => victimDied.TrySetResult();

        victim.Attributes![Stats.CurrentHealth] = 100;
        victim.Money = 1_000;
        var victimItem = CreateItem();
        await victim.Inventory!.AddItemAsync(20, victimItem).ConfigureAwait(false);

        if (tradeOpened)
        {
            await OpenTradeAsync(victim, partner).ConfigureAwait(false);
            await new MoveItemAction().MoveItemAsync(victim, 20, Storages.Inventory, 0, Storages.Trade)
                .ConfigureAwait(false);
            await new TradeMoneyAction().TradeMoneyAsync(victim, 400).ConfigureAwait(false);
        }
        else
        {
            var requested = await new TradeRequestAction().RequestTradeAsync(victim, partner).ConfigureAwait(false);
            Assert.That(requested, Is.True);
        }

        await partner.RunPersistenceExclusiveAsync(
            () => victim.ApplyPoisonDamageAsync(partner, 10_000)).ConfigureAwait(false);
        await victimDied.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        victim.ClearRespawnAfterDeathToken();

        Assert.That(victim.PlayerState.CurrentState, Is.EqualTo(PlayerState.Dead));
        Assert.That(partner.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(victim.TradingPartner, Is.Null);
        Assert.That(partner.TradingPartner, Is.Null);
        Assert.That(victim.BackupInventory, Is.Null);
        Assert.That(victim.Money, Is.EqualTo(1_000));
        Assert.That(victim.Inventory.ItemStorage.Items, Has.Some.SameAs(victimItem));
    }

    /// <summary>
    /// A player-owned <see cref="AttackerSurrogate"/> kill under a higher-<c>InstanceId</c> owner's
    /// persistence scope cancels the victim's trade and completes death cleanly.
    /// </summary>
    [Test]
    public async Task SurrogateKillUnderHigherInstanceIdPersistenceLockCancelsLowerIdTradeAsync()
    {
        var victim = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var partner = await PlayerTestHelper.CreatePlayerAsync(victim.GameContext).ConfigureAwait(false);
        var owner = await PlayerTestHelper.CreatePlayerAsync(victim.GameContext).ConfigureAwait(false);
        Assert.That(victim.PlayerState.InstanceId, Is.LessThan(owner.PlayerState.InstanceId));

        var victimDied = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        victim.Died += (_, _) => victimDied.TrySetResult();

        victim.Attributes![Stats.CurrentHealth] = 100;
        await OpenTradeAsync(victim, partner).ConfigureAwait(false);
        var surrogate = new AttackerSurrogate(owner, owner.Attributes!);

        await owner.RunPersistenceExclusiveAsync(
            () => victim.ApplyPoisonDamageAsync(surrogate, 10_000)).ConfigureAwait(false);
        await victimDied.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        victim.ClearRespawnAfterDeathToken();

        Assert.That(victim.PlayerState.CurrentState, Is.EqualTo(PlayerState.Dead));
        Assert.That(partner.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(victim.TradingPartner, Is.Null);
        Assert.That(partner.TradingPartner, Is.Null);
    }

    /// <summary>
    /// Killing a trading victim while the victim's persistence lock is concurrently held returns
    /// without blocking the attacker's persistence lock (preventing AB-BA deadlock), then completes
    /// trade cancellation and death once the victim lock releases.
    /// </summary>
    [Test]
    public async Task MutualLockContentionDuringPvpTradeKillDoesNotDeadlockAsync()
    {
        var victim = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var partner = await PlayerTestHelper.CreatePlayerAsync(victim.GameContext).ConfigureAwait(false);
        var attacker = await PlayerTestHelper.CreatePlayerAsync(victim.GameContext).ConfigureAwait(false);

        var victimDied = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        victim.Died += (_, _) => victimDied.TrySetResult();
        victim.Attributes![Stats.CurrentHealth] = 100;
        victim.Money = 1_000;
        var victimItem = CreateItem();
        await victim.Inventory!.AddItemAsync(20, victimItem).ConfigureAwait(false);
        await OpenTradeAsync(victim, partner).ConfigureAwait(false);
        await new MoveItemAction().MoveItemAsync(victim, 20, Storages.Inventory, 0, Storages.Trade)
            .ConfigureAwait(false);
        await new TradeMoneyAction().TradeMoneyAsync(victim, 400).ConfigureAwait(false);

        var victimLocked = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseVictim = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        Task victimHoldTask;
        using (ExecutionContext.SuppressFlow())
        {
            victimHoldTask = Task.Run(() => victim.RunPersistenceExclusiveAsync(async () =>
            {
                victimLocked.TrySetResult();
                await releaseVictim.Task.ConfigureAwait(false);
            }).AsTask());
        }

        await victimLocked.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        try
        {
            // Attacker holding its own persistence lock must return without waiting on victim's lock.
            await attacker.RunPersistenceExclusiveAsync(
                () => victim.ApplyPoisonDamageAsync(attacker, 10_000)).AsTask()
                .WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        }
        finally
        {
            releaseVictim.TrySetResult();
        }

        await victimHoldTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await victimDied.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        victim.ClearRespawnAfterDeathToken();

        Assert.That(victim.PlayerState.CurrentState, Is.EqualTo(PlayerState.Dead));
        Assert.That(partner.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(victim.BackupInventory, Is.Null);
        Assert.That(victim.Money, Is.EqualTo(1_000));
        Assert.That(victim.Inventory.ItemStorage.Items, Has.Some.SameAs(victimItem));
    }

    private static async Task OpenTradeAsync(Player requester, Player partner)
    {
        var requested = await new TradeRequestAction().RequestTradeAsync(requester, partner).ConfigureAwait(false);
        Assert.That(requested, Is.True);
        await new TradeAcceptAction().HandleTradeAcceptAsync(partner, true).ConfigureAwait(false);
        Assert.That(requester.PlayerState.CurrentState, Is.EqualTo(PlayerState.TradeOpened));
        Assert.That(partner.PlayerState.CurrentState, Is.EqualTo(PlayerState.TradeOpened));
    }

    private static Item CreateItem()
    {
        var item = new Mock<Item>();
        item.SetupAllProperties();
        item.Object.Definition = new ItemDefinition { Width = 1, Height = 1 };
        item.Setup(i => i.ItemOptions).Returns(new List<ItemOptionLink>());
        return item.Object;
    }
}
