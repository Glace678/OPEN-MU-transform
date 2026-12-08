// <copyright file="OrderedRecoveryWindowTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Economy;

using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;

/// <summary>Verifies that a failed shop commit releases both participants for an immediate ordinary retry.</summary>
[TestFixture]
public sealed class OrderedRecoveryWindowTests
{
    /// <summary>Runs opposite-order retries on eight independent pairs alongside ordinary player saves.</summary>
    /// <returns>The completion of all sixteen participating sessions.</returns>
    [Test]
    public async Task RolledBackPairsCanRetryWithoutDuplicatingMoneyOrItemsAsync()
    {
        var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var lanes = new List<Task>();
        for (int lane = 0; lane < 8; lane++)
        {
            var fixture = new EconomyFixture { YieldOnSave = true };
            var players = await fixture.CreateAsync(2);
            int buyerIndex = lane % 2;
            int sellerIndex = 1 - buyerIndex;
            var buyer = players[buyerIndex];
            var seller = players[sellerIndex];
            var item = EconomyFixture.NewItem(seller);
            seller.PersistenceContext.Attach(item);
            var slot = InventoryConstants.FirstStoreItemSlotIndex;
            item.StorePrice = 45;
            Assert.That(await seller.ShopStorage!.AddItemAsync(slot, item), Is.True);
            seller.ShopStorage.StoreOpen = true;
            buyer.Money = 100;

            async Task SettleAsync()
            {
                await start.Task;
                var purchase = new BuyRequestAction();
                fixture.FailNextTradeSave = true;
                await purchase.BuyItemAsync(buyer, seller, slot);
                Assert.That(seller.ShopStorage.GetItem(slot), Is.SameAs(item));
                Assert.That(item.StorePrice, Is.EqualTo(45));
                Assert.That((buyer.Money, seller.Money), Is.EqualTo((100, 0)));
                Assert.That(fixture.Players[sellerIndex].Attached.Contains(item), Is.True);

                await Task.WhenAll(
                    purchase.BuyItemAsync(buyer, seller, slot).AsTask(),
                    buyer.SaveProgressAsync().AsTask(),
                    seller.SaveProgressAsync().AsTask());
                Assert.That((buyer.Money, seller.Money), Is.EqualTo((55, 45)));
                Assert.That(seller.ShopStorage.GetItem(slot), Is.Null);
                Assert.That(buyer.Inventory!.Items.Count(i => ReferenceEquals(i, item)), Is.EqualTo(1));
                Assert.That(fixture.Players[buyerIndex].Attached.Contains(item), Is.True);
                Assert.That(fixture.Players[sellerIndex].Attached.Contains(item), Is.False);
                Assert.That(fixture.Players.Concat(fixture.Trades).Sum(m => m.Overlaps), Is.Zero);
            }

            lanes.Add(SettleAsync());
        }

        start.SetResult();
        await Task.WhenAll(lanes).WaitAsync(TimeSpan.FromSeconds(10));
    }
}
