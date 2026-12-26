// <copyright file="DroppedMoneyTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;
using NUnit.Framework;

/// <summary>
/// Tests for the <see cref="DroppedMoney"/>.
/// </summary>
[TestFixture]
public class DroppedMoneyTest
{
    private const uint DroppedAmount = 1000;

    /// <summary>
    /// Tests that a failed pick up doesn't consume the drop, so it's still available for the next player.
    /// A player at the maximum inventory money can't take it, and used to claim it nevertheless - which left
    /// it lying on the map, unpickable for everyone until it expired.
    /// </summary>
    [Test]
    public async Task FailedPickUpKeepsMoneyAvailableAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        var maximumMoney = player.GameContext.Configuration.MaximumInventoryMoney;
        player.Money = maximumMoney;

        var money = new DroppedMoney(DroppedAmount, new Point(100, 100), player.CurrentMap!);

        Assert.That(await money.TryPickUpByAsync(player).ConfigureAwait(false), Is.False);
        Assert.That(player.Money, Is.EqualTo(maximumMoney));

        var otherPlayer = await PlayerTestHelper.CreatePlayerAsync(player.GameContext).ConfigureAwait(false);
        otherPlayer.Money = 0;

        Assert.That(await money.TryPickUpByAsync(otherPlayer).ConfigureAwait(false), Is.True);
        Assert.That(otherPlayer.Money, Is.EqualTo((int)DroppedAmount));
    }

    /// <summary>
    /// Tests that a successful pick up still consumes the drop, so it can't be picked up twice.
    /// </summary>
    [Test]
    public async Task SuccessfulPickUpConsumesMoneyAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        player.Money = 0;

        var money = new DroppedMoney(DroppedAmount, new Point(100, 100), player.CurrentMap!);

        Assert.That(await money.TryPickUpByAsync(player).ConfigureAwait(false), Is.True);
        Assert.That(player.Money, Is.EqualTo((int)DroppedAmount));

        var otherPlayer = await PlayerTestHelper.CreatePlayerAsync(player.GameContext).ConfigureAwait(false);
        otherPlayer.Money = 0;

        Assert.That(await money.TryPickUpByAsync(otherPlayer).ConfigureAwait(false), Is.False);
        Assert.That(otherPlayer.Money, Is.EqualTo(0));
    }

    /// <summary>
    /// Tests that money earned by one party can still be picked up by a stranger's party - money has no
    /// owner - and is then split equally between the picking party, because there is no experience of theirs
    /// to follow. The earner, who is not in the picking party, receives nothing.
    /// </summary>
    [Test]
    public async Task StrangerPartySplitsPickedUpMoneyEquallyAsync()
    {
        var earner = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var gameContext = earner.GameContext;
        gameContext.Configuration.MaximumInventoryMoney = int.MaxValue;

        var strangerParty = CreateParty();
        var stranger1 = await AddPartyMemberAsync(gameContext, strangerParty).ConfigureAwait(false);
        var stranger2 = await AddPartyMemberAsync(gameContext, strangerParty).ConfigureAwait(false);

        // The money was earned by 'earner', who is in neither of the picking party's members.
        var shares = new[] { new MoneyShare(earner, DroppedAmount) };
        var money = new DroppedMoney(DroppedAmount, new Point(100, 100), stranger1.CurrentMap!, shares);

        Assert.That(await money.TryPickUpByAsync(stranger1).ConfigureAwait(false), Is.True);
        Assert.That(earner.Money, Is.EqualTo(0));
        Assert.That(stranger1.Money + stranger2.Money, Is.EqualTo((int)DroppedAmount));
        Assert.That(stranger1.Money, Is.EqualTo((int)DroppedAmount / 2));
        Assert.That(stranger2.Money, Is.EqualTo((int)DroppedAmount / 2));
    }

    /// <summary>
    /// Tests that when the earning party picks its own money up, it follows the recorded shares
    /// (proportional to the experience each member gained) instead of being split equally.
    /// </summary>
    [Test]
    public async Task EarningPartyReceivesMoneyByExperienceShareAsync()
    {
        var big = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var gameContext = big.GameContext;
        gameContext.Configuration.MaximumInventoryMoney = int.MaxValue;

        var party = CreateParty();
        await party.AddAsync(big).ConfigureAwait(false);
        var small = await AddPartyMemberAsync(gameContext, party).ConfigureAwait(false);

        var shares = new[]
        {
            new MoneyShare(big, 800),
            new MoneyShare(small, 200),
        };
        var money = new DroppedMoney(DroppedAmount, new Point(100, 100), big.CurrentMap!, shares);

        Assert.That(await money.TryPickUpByAsync(big).ConfigureAwait(false), Is.True);
        Assert.That(big.Money, Is.EqualTo(800));
        Assert.That(small.Money, Is.EqualTo(200));
    }

    /// <summary>
    /// Tests that concurrent pickup and disposal either pay Zen once or expire without paying,
    /// and remove the drop from the map only once.
    /// </summary>
    [Test]
    public async Task ConcurrentPickUpAndDisposePaysOnceOrExpiresOnceAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        var map = player.CurrentMap!;

        for (var iteration = 0; iteration < 50; iteration++)
        {
            player.Money = 0;
            var money = new DroppedMoney(DroppedAmount, new Point(100, 100), map);
            await map.AddAsync(money).ConfigureAwait(false);

            var removedCount = 0;
            AsyncEventHandler<(GameMap Map, ILocateable Object)> handler = args =>
            {
                if (ReferenceEquals(args.Object, money))
                {
                    Interlocked.Increment(ref removedCount);
                }

                return ValueTask.CompletedTask;
            };

            map.ObjectRemoved += handler;
            try
            {
                var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
                var pickUpTask = Task.Run(async () =>
                {
                    await startGate.Task.ConfigureAwait(false);
                    return await money.TryPickUpByAsync(player).ConfigureAwait(false);
                });
                var disposeTask = Task.Run(async () =>
                {
                    await startGate.Task.ConfigureAwait(false);
                    await money.DisposeAsync().ConfigureAwait(false);
                });

                startGate.SetResult();
                await Task.WhenAll(pickUpTask, disposeTask).ConfigureAwait(false);

                var pickedUp = await pickUpTask.ConfigureAwait(false);
                var expectedMoney = pickedUp ? (int)DroppedAmount : 0;
                Assert.That(player.Money, Is.EqualTo(expectedMoney));
                Assert.That(removedCount, Is.EqualTo(1));
                Assert.That(map.GetDrop(money.Id), Is.Not.SameAs(money));
                Assert.That(await money.TryPickUpByAsync(player).ConfigureAwait(false), Is.False);
                Assert.That(player.Money, Is.EqualTo(expectedMoney));
            }
            finally
            {
                map.ObjectRemoved -= handler;
            }
        }
    }

    /// <summary>
    /// Tests that concurrent pickup and expiry timer firing pay at most once and remove the drop once.
    /// </summary>
    [Test]
    public async Task ConcurrentPickUpAndExpiryTimerPaysOnceOrExpiresOnceAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        var shortExpiryMap = new GameMap(player.CurrentMap!.Definition, TimeSpan.FromMilliseconds(5), 8);

        for (var iteration = 0; iteration < 25; iteration++)
        {
            player.Money = 0;
            var removedCount = 0;
            var removedSignal = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            DroppedMoney? money = null;

            AsyncEventHandler<(GameMap Map, ILocateable Object)> handler = args =>
            {
                if (ReferenceEquals(args.Object, money))
                {
                    Interlocked.Increment(ref removedCount);
                    removedSignal.TrySetResult();
                }

                return ValueTask.CompletedTask;
            };

            shortExpiryMap.ObjectRemoved += handler;
            try
            {
                money = new DroppedMoney(DroppedAmount, new Point(100, 100), shortExpiryMap);
                await shortExpiryMap.AddAsync(money).ConfigureAwait(false);

                await Task.Delay(iteration % 8).ConfigureAwait(false);
                var pickedUp = await money.TryPickUpByAsync(player).ConfigureAwait(false);

                await removedSignal.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
                await Task.Delay(15).ConfigureAwait(false);

                var expectedMoney = pickedUp ? (int)DroppedAmount : 0;
                Assert.That(player.Money, Is.EqualTo(expectedMoney));
                Assert.That(removedCount, Is.EqualTo(1));
                Assert.That(await money.TryPickUpByAsync(player).ConfigureAwait(false), Is.False);
            }
            finally
            {
                shortExpiryMap.ObjectRemoved -= handler;
            }
        }
    }

    /// <summary>
    /// Tests that calling <see cref="AsyncDisposable.DisposeAsync"/> twice invokes map removal only once.
    /// </summary>
    [Test]
    public async Task DisposeTwiceRemovesFromMapOnceAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var map = player.CurrentMap!;
        var money = new DroppedMoney(DroppedAmount, new Point(100, 100), map);
        await map.AddAsync(money).ConfigureAwait(false);

        var removedCount = 0;
        AsyncEventHandler<(GameMap Map, ILocateable Object)> handler = args =>
        {
            if (ReferenceEquals(args.Object, money))
            {
                Interlocked.Increment(ref removedCount);
            }

            return ValueTask.CompletedTask;
        };

        map.ObjectRemoved += handler;
        try
        {
            var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var firstDispose = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                await money.DisposeAsync().ConfigureAwait(false);
            });
            var secondDispose = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                await money.DisposeAsync().ConfigureAwait(false);
            });

            startGate.SetResult();
            await Task.WhenAll(firstDispose, secondDispose).ConfigureAwait(false);
            await money.DisposeAsync().ConfigureAwait(false);

            Assert.That(removedCount, Is.EqualTo(1));
            Assert.That(money.IsDisposed, Is.True);
            Assert.That(map.GetDrop(money.Id), Is.Not.SameAs(money));
        }
        finally
        {
            map.ObjectRemoved -= handler;
        }
    }

    /// <summary>
    /// Tests that a failed pickup keeps the drop available so the expiry timer can still clean it up.
    /// </summary>
    [Test]
    public async Task FailedPickUpStillAllowsExpiryAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        player.Money = int.MaxValue;

        var shortExpiryMap = new GameMap(player.CurrentMap!.Definition, TimeSpan.FromMilliseconds(30), 8);
        var removedCount = 0;
        var removedSignal = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        DroppedMoney? money = null;

        AsyncEventHandler<(GameMap Map, ILocateable Object)> handler = args =>
        {
            if (ReferenceEquals(args.Object, money))
            {
                Interlocked.Increment(ref removedCount);
                removedSignal.TrySetResult();
            }

            return ValueTask.CompletedTask;
        };

        shortExpiryMap.ObjectRemoved += handler;
        try
        {
            money = new DroppedMoney(DroppedAmount, new Point(100, 100), shortExpiryMap);
            await shortExpiryMap.AddAsync(money).ConfigureAwait(false);

            Assert.That(await money.TryPickUpByAsync(player).ConfigureAwait(false), Is.False);

            await removedSignal.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(removedCount, Is.EqualTo(1));
            Assert.That(money.IsDisposed, Is.True);
        }
        finally
        {
            shortExpiryMap.ObjectRemoved -= handler;
        }
    }

    /// <summary>
    /// Tests that repeated failing pickups racing with the expiry timer never swallow the expiry
    /// or leave a ghost money drop on the map.
    /// </summary>
    [Test]
    public async Task RepeatedFailedPickUpsRacingExpiryAlwaysExpireAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        player.Money = int.MaxValue;

        var shortExpiryMap = new GameMap(player.CurrentMap!.Definition, TimeSpan.FromMilliseconds(10), 8);

        for (var iteration = 0; iteration < 15; iteration++)
        {
            var removedCount = 0;
            var removedSignal = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            DroppedMoney? money = null;

            AsyncEventHandler<(GameMap Map, ILocateable Object)> handler = args =>
            {
                if (ReferenceEquals(args.Object, money))
                {
                    Interlocked.Increment(ref removedCount);
                    removedSignal.TrySetResult();
                }

                return ValueTask.CompletedTask;
            };

            shortExpiryMap.ObjectRemoved += handler;
            try
            {
                money = new DroppedMoney(DroppedAmount, new Point(100, 100), shortExpiryMap);
                await shortExpiryMap.AddAsync(money).ConfigureAwait(false);

                using var stop = new CancellationTokenSource();
                var retryTask = Task.Run(async () =>
                {
                    while (!stop.IsCancellationRequested)
                    {
                        var picked = await money.TryPickUpByAsync(player).ConfigureAwait(false);
                        Assert.That(picked, Is.False);
                    }
                });

                try
                {
                    await removedSignal.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
                }
                finally
                {
                    stop.Cancel();
                    await retryTask.ConfigureAwait(false);
                }

                Assert.That(removedCount, Is.EqualTo(1));
                Assert.That(money.IsDisposed, Is.True);
                Assert.That(player.Money, Is.EqualTo(int.MaxValue));
            }
            finally
            {
                shortExpiryMap.ObjectRemoved -= handler;
            }
        }
    }

    private static Party CreateParty()
    {
        // The party manager of the lightweight test context has a maximum size of zero, which would
        // reject every member. A stand-alone party with a real size is enough for the money distribution.
        var partyManager = new PartyManager(5, new NullLogger<Party>());
        return new Party(partyManager, 5, new NullLogger<Party>());
    }

    private static async ValueTask<Player> AddPartyMemberAsync(IGameContext gameContext, Party party)
    {
        // The test helper already enters the player into the world, so it shares the live map of the
        // context with the other members created from the same context - which is what the money
        // distribution's eligibility check compares.
        var player = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        await party.AddAsync(player).ConfigureAwait(false);
        return player;
    }
}
