// <copyright file="PersistenceBoundaryRegressionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Economy;

using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;
using MUnique.OpenMU.GameLogic.PlugIns;

/// <summary>Drives real domain actions while injecting failures only at the persistence boundary.</summary>
[TestFixture]
public class PersistenceBoundaryRegressionTests
{
    /// <summary>The autosave predicate is rechecked after a queued caller obtains the persistence lock.</summary>
    [Test]
    public async Task AutosaveRechecksStateAfterLockAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        var context = (GameContext)player.GameContext;
        await context.AddPlayerAsync(player).ConfigureAwait(false);
        var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        Task blocker;
        using (ExecutionContext.SuppressFlow())
        {
            blocker = Task.Run(async () => await player.RunPersistenceExclusiveAsync(async () =>
            {
                entered.SetResult();
                await release.Task.ConfigureAwait(false);
                Assert.That(await player.PlayerState.TryAdvanceToAsync(PlayerState.TradeRequested), Is.True);
                Assert.That(await player.PlayerState.TryAdvanceToAsync(PlayerState.TradeOpened), Is.True);
            }).ConfigureAwait(false));
        }

        await entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var calls = fixture.Players[0].Calls;
        var save = new PeriodicSaveProgressPlugIn().ExecuteTaskAsync(context).AsTask();
        Assert.That(save.IsCompleted, Is.False, "The autosave should be queued behind the player action.");
        release.SetResult();
        await Task.WhenAll(blocker, save).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(fixture.Players[0].Calls, Is.EqualTo(calls));
    }

    /// <summary>A failed jewel save restores the actual input identities, original slots and paid fee.</summary>
    [TestCase(false)]
    [TestCase(true)]
    public async Task JewelFailureRestoresInputsAsync(bool throws)
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        var single = new ItemDefinition { Width = 1, Height = 1 };
        var bundle = new ItemDefinition { Width = 1, Height = 1 };
        Mock.Get(player.GameContext.Configuration).SetupGet(config => config.JewelMixes)
            .Returns(new List<JewelMix> { new() { Number = 1, SingleJewel = single, MixedJewel = bundle } });
        player.OpenedNpc = new NonPlayerCharacter(null!, new MonsterDefinition { NpcWindow = NpcWindow.Lahap }, null!);
        Assert.That(await player.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened), Is.True);
        var inputs = new List<MUnique.OpenMU.DataModel.Entities.Item>();
        for (byte slot = 20; slot < 30; slot++)
        {
            var item = EconomyFixture.NewItem(player, single);
            inputs.Add(item);
            Assert.That(await player.Inventory!.AddItemAsync(slot, item), Is.True);
        }

        player.Money = 1_000_000;
        fixture.Players[0].FailSave = !throws;
        fixture.Players[0].ThrowOnSave = throws;
        await new ItemStackAction().StackItemsAsync(player, 1, 10).ConfigureAwait(false);
        Assert.That(player.Inventory!.Items, Is.EquivalentTo(inputs));
        Assert.That(inputs.Select(item => item.ItemSlot), Is.EqualTo(Enumerable.Range(20, 10)));
        Assert.That(player.Money, Is.EqualTo(1_000_000));
        Assert.That(fixture.Players[0].Attached.OfType<MUnique.OpenMU.DataModel.Entities.Item>(),
            Is.EquivalentTo(inputs));
    }

    /// <summary>An uncommitted seller item cannot enter an independent settlement context.</summary>
    [TestCase(0, false)]
    [TestCase(1, false)]
    [TestCase(0, true)]
    [TestCase(1, true)]
    public async Task ShopBaselineFailureDoesNotTransferAsync(int failedPlayer, bool throws)
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2).ConfigureAwait(false);
        var (buyer, seller) = (players[0], players[1]);
        var item = EconomyFixture.NewItem(seller);
        item.StorePrice = 45;
        var slot = InventoryConstants.FirstStoreItemSlotIndex;
        Assert.That(await seller.ShopStorage!.AddItemAsync(slot, item), Is.True);
        seller.ShopStorage.StoreOpen = true;
        buyer.Money = 100;
        fixture.Players[failedPlayer].FailSave = !throws;
        fixture.Players[failedPlayer].ThrowOnSave = throws;
        await new BuyRequestAction().BuyItemAsync(buyer, seller, slot).ConfigureAwait(false);
        Assert.That((buyer.Money, seller.Money), Is.EqualTo((100, 0)));
        Assert.That(seller.ShopStorage.GetItem(slot), Is.SameAs(item));
        Assert.That(fixture.Trades, Is.Empty);
    }
}
