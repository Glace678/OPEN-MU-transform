// <copyright file="DroppedMoneyTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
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
    /// Verifies that disposing a money drop removes it from the map and returns its drop ID even when
    /// the expiry timer was already cleared before <see cref="AsyncDisposable.DisposeAsync"/> runs.
    /// </summary>
    [Test]
    public async Task DisposeAsyncRemovesFromMapEvenWhenTimerAlreadyNullAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var map = player.CurrentMap!;
        var dropPosition = new Point(100, 100);
        var money = new DroppedMoney(DroppedAmount, dropPosition, map);
        await map.AddAsync(money).ConfigureAwait(false);
        var dropId = money.Id;

        var timerField = typeof(DroppedMoney).GetField("_removeTimer", BindingFlags.Instance | BindingFlags.NonPublic)!;
        var existingTimer = (Timer?)timerField.GetValue(money);
        timerField.SetValue(money, null);
        if (existingTimer is not null)
        {
            await existingTimer.DisposeAsync().ConfigureAwait(false);
        }

        await money.DisposeAsync().ConfigureAwait(false);

        Assert.That(money.IsDisposed, Is.True);
        Assert.That(map.GetDrop(dropId), Is.Null);
        Assert.That(map.GetDropsInRange(dropPosition, 10), Is.Empty);

        var nextMoney = new DroppedMoney(DroppedAmount, dropPosition, map);
        await map.AddAsync(nextMoney).ConfigureAwait(false);
        Assert.That(nextMoney.Id, Is.EqualTo(dropId));
        await nextMoney.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that repeated and concurrent <see cref="AsyncDisposable.DisposeAsync"/> calls are idempotent,
    /// remove the drop from spatial buckets cleanly, and do not leak drop IDs.
    /// </summary>
    [Test]
    public async Task RepeatedDisposeAsyncIsIdempotentAndDoesNotLeakDropIdAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var map = player.CurrentMap!;
        var dropPosition = new Point(105, 105);
        var money = new DroppedMoney(DroppedAmount, dropPosition, map);
        await map.AddAsync(money).ConfigureAwait(false);
        var dropId = money.Id;

        var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var tasks = Enumerable.Range(0, 8)
            .Select(_ => Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                await money.DisposeAsync().ConfigureAwait(false);
            }))
            .ToArray();

        startGate.SetResult();
        await Task.WhenAll(tasks).ConfigureAwait(false);
        await money.DisposeAsync().ConfigureAwait(false);

        Assert.That(money.IsDisposed, Is.True);
        Assert.That(map.GetDrop(dropId), Is.Null);
        Assert.That(map.GetDropsInRange(dropPosition, 10), Is.Empty);

        var nextMoney = new DroppedMoney(DroppedAmount, dropPosition, map);
        await map.AddAsync(nextMoney).ConfigureAwait(false);
        Assert.That(nextMoney.Id, Is.EqualTo(dropId));
        await nextMoney.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that simultaneous pickup and timer expiry are serialized under the pickup lock so either
    /// the player receives the Zen once or expiry removes the drop cleanly, with zero leaked drop IDs.
    /// </summary>
    [Test]
    public async Task ConcurrentPickUpAndExpiryAreMutuallyExclusiveAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        var map = player.CurrentMap!;
        var dropPosition = new Point(110, 110);
        ushort? firstDropId = null;

        for (var iteration = 0; iteration < 120; iteration++)
        {
            player.Money = 0;
            var money = new DroppedMoney(DroppedAmount, dropPosition, map);
            await map.AddAsync(money).ConfigureAwait(false);
            firstDropId ??= money.Id;

            Assert.That(money.Id, Is.EqualTo(firstDropId.Value));

            var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var pickUpTask = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                return await money.TryPickUpByAsync(player).ConfigureAwait(false);
            });
            var expireTask = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                await money.ExpireAsync().ConfigureAwait(false);
            });

            startGate.SetResult();
            var pickedUp = await pickUpTask.ConfigureAwait(false);
            await expireTask.ConfigureAwait(false);

            Assert.That(player.Money, Is.EqualTo(pickedUp ? (int)DroppedAmount : 0));
            Assert.That(money.IsDisposed, Is.True);
            Assert.That(map.GetDrop(money.Id), Is.Null);
            Assert.That(map.GetDropsInRange(dropPosition, 10), Is.Empty);
            Assert.That(await money.TryPickUpByAsync(player).ConfigureAwait(false), Is.False);
        }
    }

    /// <summary>
    /// Verifies that a failed pickup (player at maximum inventory money) racing with expiry or direct
    /// disposal never resurrects pickup availability or leaves the drop on the map.
    /// </summary>
    [Test]
    public async Task FailedPickUpWhileExpiringDoesNotResurrectDropAsync()
    {
        var fullPlayer = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        fullPlayer.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        fullPlayer.Money = int.MaxValue;

        var eligiblePlayer = await PlayerTestHelper.CreatePlayerAsync(fullPlayer.GameContext).ConfigureAwait(false);
        eligiblePlayer.Money = 0;
        var map = fullPlayer.CurrentMap!;
        var dropPosition = new Point(115, 115);

        var disposedMoney = new DroppedMoney(DroppedAmount, dropPosition, map);
        await map.AddAsync(disposedMoney).ConfigureAwait(false);
        await disposedMoney.DisposeAsync().ConfigureAwait(false);
        Assert.That(await disposedMoney.TryPickUpByAsync(fullPlayer).ConfigureAwait(false), Is.False);
        Assert.That(await disposedMoney.TryPickUpByAsync(eligiblePlayer).ConfigureAwait(false), Is.False);
        Assert.That(eligiblePlayer.Money, Is.EqualTo(0));

        for (var iteration = 0; iteration < 60; iteration++)
        {
            var money = new DroppedMoney(DroppedAmount, dropPosition, map);
            await map.AddAsync(money).ConfigureAwait(false);
            var dropId = money.Id;

            var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var failedPickUpTask = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                return await money.TryPickUpByAsync(fullPlayer).ConfigureAwait(false);
            });
            var expireTask = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                await money.ExpireAsync().ConfigureAwait(false);
            });

            startGate.SetResult();
            Assert.That(await failedPickUpTask.ConfigureAwait(false), Is.False);
            await expireTask.ConfigureAwait(false);

            Assert.That(money.IsDisposed, Is.True);
            Assert.That(map.GetDrop(dropId), Is.Null);
            Assert.That(map.GetDropsInRange(dropPosition, 10), Is.Empty);
            Assert.That(await money.TryPickUpByAsync(eligiblePlayer).ConfigureAwait(false), Is.False);
            Assert.That(eligiblePlayer.Money, Is.EqualTo(0));
        }
    }

    /// <summary>
    /// Runs a fixed-seed oracle replay mixing spawns, pickups, failed pickups, expirations, direct disposals,
    /// and pickup/expiry races, verifying Zen conservation, empty spatial buckets, and bounded ID recycling.
    /// </summary>
    [Test]
    public async Task FixedSeedOracleReplayMatchesDroppedMoneyLifecycleAsync()
    {
        var eligibleFirst = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var gameContext = eligibleFirst.GameContext;
        gameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        eligibleFirst.Money = 0;

        var eligibleSecond = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        eligibleSecond.Money = 0;

        var fullPlayer = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        fullPlayer.Money = int.MaxValue;

        var map = eligibleFirst.CurrentMap!;
        var players = new[] { eligibleFirst, eligibleSecond, fullPlayer };
        var random = new Random(20260402);
        var activeDrops = new List<DroppedMoney>();
        var seenDropIds = new HashSet<ushort>();
        var peakConcurrentDrops = 0;
        long expectedTotalZen = 0;

        for (var step = 0; step < 150; step++)
        {
            var action = activeDrops.Count == 0 ? 0 : random.Next(5);
            if (action == 0)
            {
                var amount = (uint)random.Next(100, 1000);
                var point = new Point((byte)random.Next(90, 140), (byte)random.Next(90, 140));
                var drop = new DroppedMoney(amount, point, map);
                await map.AddAsync(drop).ConfigureAwait(false);
                activeDrops.Add(drop);
                seenDropIds.Add(drop.Id);
                peakConcurrentDrops = Math.Max(peakConcurrentDrops, activeDrops.Count);
                continue;
            }

            var index = random.Next(activeDrops.Count);
            var target = activeDrops[index];
            expectedTotalZen += await ExecuteOracleActionAsync(action, target, players, random, activeDrops, index)
                .ConfigureAwait(false);
        }

        foreach (var remaining in activeDrops)
        {
            await remaining.ExpireAsync().ConfigureAwait(false);
        }

        Assert.That((long)eligibleFirst.Money + eligibleSecond.Money, Is.EqualTo(expectedTotalZen));
        Assert.That(fullPlayer.Money, Is.EqualTo(int.MaxValue));
        Assert.That(map.GetDropsInRange(new Point(115, 115), 255), Is.Empty);
        Assert.That(seenDropIds.Count, Is.LessThanOrEqualTo(peakConcurrentDrops));
        foreach (var dropId in seenDropIds)
        {
            Assert.That(map.GetDrop(dropId), Is.Null);
        }
    }

    /// <summary>
    /// Verifies that direct <see cref="AsyncDisposable.DisposeAsync"/> racing with <see cref="DroppedMoney.TryPickUpByAsync"/>
    /// never pays Zen after disposal and cleanly removes the drop without leaking IDs.
    /// </summary>
    [Test]
    public async Task DirectDisposeAsyncSynchronizesWithConcurrentPickUpAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        var map = player.CurrentMap!;
        var dropPosition = new Point(120, 120);
        ushort? firstDropId = null;

        for (var iteration = 0; iteration < 80; iteration++)
        {
            player.Money = 0;
            var money = new DroppedMoney(DroppedAmount, dropPosition, map);
            await map.AddAsync(money).ConfigureAwait(false);
            firstDropId ??= money.Id;

            Assert.That(money.Id, Is.EqualTo(firstDropId.Value));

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
            var pickedUp = await pickUpTask.ConfigureAwait(false);
            await disposeTask.ConfigureAwait(false);

            Assert.That(player.Money, Is.EqualTo(pickedUp ? (int)DroppedAmount : 0));
            Assert.That(money.IsDisposed, Is.True);
            Assert.That(map.GetDrop(money.Id), Is.Null);
            Assert.That(map.GetDropsInRange(dropPosition, 10), Is.Empty);
            Assert.That(await money.TryPickUpByAsync(player).ConfigureAwait(false), Is.False);
        }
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

    private static async ValueTask<long> ExecuteOracleActionAsync(
        int action,
        DroppedMoney target,
        Player[] players,
        Random random,
        List<DroppedMoney> activeDrops,
        int index)
    {
        if (action == 1)
        {
            var picker = players[random.Next(players.Length)];
            var pickedUp = await target.TryPickUpByAsync(picker).ConfigureAwait(false);
            var expectedSuccess = picker.Money < int.MaxValue;
            Assert.That(pickedUp, Is.EqualTo(expectedSuccess));
            if (pickedUp)
            {
                activeDrops.RemoveAt(index);
                return target.Amount;
            }

            return 0;
        }

        if (action == 2)
        {
            await target.ExpireAsync().ConfigureAwait(false);
            activeDrops.RemoveAt(index);
            return 0;
        }

        if (action == 3)
        {
            await target.DisposeAsync().ConfigureAwait(false);
            activeDrops.RemoveAt(index);
            return 0;
        }

        var racer = players[random.Next(2)];
        var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var pickTask = Task.Run(async () =>
        {
            await startGate.Task.ConfigureAwait(false);
            return await target.TryPickUpByAsync(racer).ConfigureAwait(false);
        });
        var expireTask = Task.Run(async () =>
        {
            await startGate.Task.ConfigureAwait(false);
            await target.ExpireAsync().ConfigureAwait(false);
        });

        startGate.SetResult();
        var wonRace = await pickTask.ConfigureAwait(false);
        await expireTask.ConfigureAwait(false);
        activeDrops.RemoveAt(index);
        return wonRace ? target.Amount : 0;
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
