// <copyright file="BotNavigatorTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Bots;
using NUnit.Framework;

/// <summary>
/// Regression tests for <see cref="BotNavigator"/> shutdown synchronization and leader settle timing.
/// </summary>
[TestFixture]
public class BotNavigatorTest
{
    /// <summary>
    /// Verifies that <see cref="AsyncDisposable.DisposeAsync"/> waits for an in-flight tick to finish before returning.
    /// </summary>
    [Test]
    public async Task DisposeAsync_DuringActiveTick_WaitsUntilTickCompletesAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);

        var tickEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var tokenCancelled = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseTick = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var tickCompleted = false;

        var navigator = new BotNavigator(
            bot,
            clock,
            async cancellationToken =>
            {
                using var registration = cancellationToken.Register(() => tokenCancelled.TrySetResult());
                tickEntered.TrySetResult();
                await releaseTick.Task.ConfigureAwait(false);
                tickCompleted = true;
            });

        navigator.Start();

        await AdvanceUntilCompletedAsync(clock, tickEntered.Task).ConfigureAwait(false);

        var disposeTask = navigator.DisposeAsync().AsTask();
        await tokenCancelled.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await Task.Yield();

        Assert.That(disposeTask.IsCompleted, Is.False, "DisposeAsync must wait for the active tick to finish.");
        Assert.That(tickCompleted, Is.False);

        releaseTick.SetResult();
        await disposeTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(tickCompleted, Is.True);
        Assert.That(navigator.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that disposing before <see cref="BotNavigator.Start"/>, repeated
    /// <see cref="AsyncDisposable.DisposeAsync"/> calls, and synchronous <see cref="Disposable.Dispose()"/> after
    /// <see cref="AsyncDisposable.DisposeAsync"/> are idempotent and throw no <see cref="ObjectDisposedException"/>.
    /// </summary>
    [Test]
    public async Task DisposeAsync_BeforeStart_AndRepeatedCalls_DoNotThrowAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);

        var navigator = new BotNavigator(bot, clock);

        await navigator.DisposeAsync().ConfigureAwait(false);
        await navigator.DisposeAsync().ConfigureAwait(false);
        navigator.Dispose();
        navigator.Start();

        Assert.That(navigator.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that repeated <see cref="AsyncDisposable.DisposeAsync"/> and synchronous
    /// <see cref="Disposable.Dispose()"/> after starting throw no <see cref="ObjectDisposedException"/>.
    /// </summary>
    [Test]
    public async Task DisposeAsync_AfterStart_RepeatedAndSyncDispose_DoNotThrowAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);

        var navigator = new BotNavigator(bot, clock);
        navigator.Start();

        await navigator.DisposeAsync().ConfigureAwait(false);
        await navigator.DisposeAsync().ConfigureAwait(false);
        navigator.Dispose();

        Assert.That(navigator.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that a leader's first visit to Lorencia (map number 0) waits the full 20-second settle delay.
    /// </summary>
    [Test]
    public async Task HasLeaderSettled_FirstVisitToLorencia_WaitsTwentySecondsAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);
        await using var navigator = new BotNavigator(bot, clock);

        var leader = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        Assert.That(leader.CurrentMap?.Definition.Number, Is.EqualTo((short)0));

        Assert.That(navigator.HasLeaderSettled(leader), Is.False);

        clock.Advance(TimeSpan.FromSeconds(19));
        Assert.That(navigator.HasLeaderSettled(leader), Is.False);

        clock.Advance(TimeSpan.FromSeconds(1));
        Assert.That(navigator.HasLeaderSettled(leader), Is.True);
    }

    /// <summary>
    /// Verifies that a leader with a null current map returns false without overwriting the tracked leader map.
    /// </summary>
    [Test]
    public async Task HasLeaderSettled_NullCurrentMap_ReturnsFalseWithoutOverwritingLeaderMapAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);
        await using var navigator = new BotNavigator(bot, clock);

        await using var leaderWithoutMap = new Player(gameContext);
        var leaderOnLorencia = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        Assert.That(leaderWithoutMap.CurrentMap, Is.Null);
        Assert.That(leaderOnLorencia.CurrentMap?.Definition.Number, Is.EqualTo((short)0));

        Assert.That(navigator.HasLeaderSettled(leaderWithoutMap), Is.False);
        Assert.That(navigator.HasLeaderSettled(leaderOnLorencia), Is.False);

        clock.Advance(TimeSpan.FromSeconds(20));
        Assert.That(navigator.HasLeaderSettled(leaderOnLorencia), Is.True);

        Assert.That(navigator.HasLeaderSettled(leaderWithoutMap), Is.False);
        Assert.That(navigator.HasLeaderSettled(leaderOnLorencia), Is.True);
    }

    private static async ValueTask AdvanceUntilCompletedAsync(ManualVirtualTimeProvider clock, Task signal)
    {
        for (var step = 0; step < 20 && !signal.IsCompleted; step++)
        {
            await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(500), TimeSpan.FromMilliseconds(250))
                .ConfigureAwait(false);
        }

        await signal.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
    }
}
