// <copyright file="GameServerLifecycleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections.Concurrent;
using System.Reflection;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Tests for <see cref="GameServer"/> lifecycle cancellation and disconnect teardown tracking.
/// </summary>
[TestFixture]
public sealed class GameServerLifecycleTests
{
    private static readonly TimeSpan TestTimeout = TimeSpan.FromSeconds(5);

    /// <summary>
    /// Verifies that a pre-canceled token aborts <see cref="GameServer.StartAsync(CancellationToken)"/>
    /// without starting any listeners or changing <see cref="GameServer.ServerState"/>.
    /// </summary>
    [Test]
    public async Task StartAsync_WithPreCanceledToken_ThrowsWithoutStartingListenersAsync()
    {
        using var server = CreateServer();
        var listener = new StubListener();
        server.AddListener(listener);

        using var cts = new CancellationTokenSource();
        cts.Cancel();

        Assert.CatchAsync<OperationCanceledException>(() => server.StartAsync(cts.Token));
        Assert.That(listener.StartCallCount, Is.EqualTo(0));
        Assert.That(server.ServerState, Is.EqualTo(ServerState.Stopped));

        await server.StartAsync(CancellationToken.None);
        Assert.That(listener.StartCallCount, Is.EqualTo(1));
        Assert.That(server.ServerState, Is.EqualTo(ServerState.Started));

        await server.ShutdownAsync();
    }

    /// <summary>
    /// Verifies that canceling <see cref="GameServer.StartAsync(CancellationToken)"/> while a listener is starting
    /// rolls the server back to <see cref="ServerState.Stopped"/> and releases the lifecycle lock.
    /// </summary>
    [Test]
    public async Task StartAsync_CanceledWhileStartingListener_RollsBackToStoppedAndReleasesLockAsync()
    {
        using var server = CreateServer();
        var startEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var startBlocker = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var listener = new StubListener(() =>
        {
            startEntered.TrySetResult();
            return new ValueTask(startBlocker.Task);
        });
        server.AddListener(listener);

        using var cts = new CancellationTokenSource();
        var startTask = server.StartAsync(cts.Token);

        await startEntered.Task.WaitAsync(TestTimeout);
        cts.Cancel();

        Assert.CatchAsync<OperationCanceledException>(async () => await startTask.WaitAsync(TestTimeout));
        Assert.That(listener.StopCallCount, Is.EqualTo(1));
        Assert.That(server.ServerState, Is.EqualTo(ServerState.Stopped));

        // Ensure the lifecycle lock was released and subsequent lifecycle calls do not hang.
        await server.ShutdownAsync().AsTask().WaitAsync(TestTimeout);
        startBlocker.TrySetResult();
    }

    /// <summary>
    /// Verifies that canceling <see cref="GameServer.StopAsync(CancellationToken)"/> bounds the drain wait,
    /// leaves <see cref="GameServer.ServerState"/> in <see cref="ServerState.Stopped"/> (not stuck in Stopping),
    /// and releases the lifecycle lock so a follow-up shutdown finishes draining.
    /// </summary>
    [Test]
    public async Task StopAsync_WhenDrainBlocksAndTokenCancels_BoundsWaitResetsStateAndReleasesLockAsync()
    {
        using var server = CreateServer();
        var listener = new StubListener();
        server.AddListener(listener);
        await server.StartAsync();

        var disconnectEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseDisconnect = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var player = new ControlledDisconnectPlayer(server.Context, disconnectEntered, releaseDisconnect);
        await listener.AcceptAsync(player);
        Assert.That(server.Context.PlayerCount, Is.EqualTo(1));

        using var cts = new CancellationTokenSource();
        var stopTask = server.StopAsync(cts.Token);

        try
        {
            await disconnectEntered.Task.WaitAsync(TestTimeout);
            cts.Cancel();

            Assert.CatchAsync<OperationCanceledException>(async () => await stopTask.WaitAsync(TestTimeout));
            Assert.That(server.ServerState, Is.EqualTo(ServerState.Stopped));
            Assert.That(listener.StopCallCount, Is.EqualTo(1));
        }
        finally
        {
            releaseDisconnect.TrySetResult();
        }

        // Lifecycle lock must be released and _drained must still be false so follow-up shutdown drains cleanly.
        await server.ShutdownAsync().AsTask().WaitAsync(TestTimeout);
        Assert.That(server.ServerState, Is.EqualTo(ServerState.Stopped));
        Assert.That(server.Context.PlayerCount, Is.EqualTo(0));
        Assert.That(player.IsDisposed, Is.True);
        Assert.That(player.InternalDisconnectCount, Is.EqualTo(1));
    }

    /// <summary>
    /// Verifies that disconnecting a player tracks a single teardown task in <c>_finishing</c>,
    /// joins it during shutdown, and removes the tracking entry once teardown completes.
    /// </summary>
    [Test]
    public async Task OnPlayerDisconnected_TracksSingleTeardownTaskAndCleansUpAfterCompletionAsync()
    {
        using var server = CreateServer();
        var listener = new StubListener();
        server.AddListener(listener);
        await server.StartAsync();

        var player = new ControlledDisconnectPlayer(server.Context);
        await listener.AcceptAsync(player);

        var finishedEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseFinished = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        player.PlayerState.StateChanged += async args =>
        {
            if (args.CurrentState == PlayerState.Finished)
            {
                finishedEntered.TrySetResult();
                await releaseFinished.Task;
            }
        };

        var finishing = GetFinishingMap(server);
        var disconnectTask = player.DisconnectAsync().AsTask();
        try
        {
            await finishedEntered.Task.WaitAsync(TestTimeout);

            Assert.That(finishing.TryGetValue(player, out var trackedTeardown), Is.True);
            Assert.That(trackedTeardown, Is.Not.Null);
            Assert.That(trackedTeardown!.IsCompleted, Is.False);
            Assert.That(finishing.Count, Is.EqualTo(1));

            var shutdownTask = server.ShutdownAsync().AsTask();
            Assert.That(shutdownTask.IsCompleted, Is.False);

            releaseFinished.TrySetResult();
            await Task.WhenAll(disconnectTask, shutdownTask).WaitAsync(TestTimeout);

            // Wait briefly for the fire-and-forget ReleaseFinishedSessionAsync finally block to remove the entry.
            var deadline = DateTime.UtcNow + TestTimeout;
            while (!finishing.IsEmpty && DateTime.UtcNow < deadline)
            {
                await Task.Delay(10);
            }

            Assert.That(finishing.IsEmpty, Is.True);
            Assert.That(player.InternalDisconnectCount, Is.EqualTo(1));
            Assert.That(player.IsDisposed, Is.True);
            Assert.That(server.Context.PlayerCount, Is.EqualTo(0));
        }
        finally
        {
            releaseFinished.TrySetResult();
        }
    }

    private static GameServer CreateServer()
    {
        var persistenceContextProvider = new InMemoryPersistenceContextProvider();
        using var configContext = persistenceContextProvider.CreateNewConfigurationContext();
        var gameConfiguration = configContext.CreateNew<GameConfiguration>();
        var serverConfiguration = configContext.CreateNew<GameServerConfiguration>();
        serverConfiguration.MaximumPlayers = 16;

        var serverDefinition = configContext.CreateNew<GameServerDefinition>();
        serverDefinition.ServerID = 1;
        serverDefinition.Description = "LifecycleTestServer";
        serverDefinition.GameConfiguration = gameConfiguration;
        serverDefinition.ServerConfiguration = serverConfiguration;

        return new GameServer(
            serverDefinition,
            Mock.Of<IGuildServer>(),
            Mock.Of<IEventPublisher>(),
            Mock.Of<ILoginServer>(),
            persistenceContextProvider,
            Mock.Of<IFriendServer>(),
            NullLoggerFactory.Instance,
            new PlugInManager(null, NullLoggerFactory.Instance, null, null),
            new ConfigurationChangeMediator());
    }

    private static ConcurrentDictionary<Player, Task> GetFinishingMap(GameServer server)
    {
        var field = typeof(GameServer).GetField("_finishing", BindingFlags.Instance | BindingFlags.NonPublic);
        Assert.That(field, Is.Not.Null);
        return (ConcurrentDictionary<Player, Task>)field!.GetValue(server)!;
    }

    private sealed class StubListener : IGameServerListener
    {
        private readonly Func<ValueTask>? _onStart;

        public StubListener(Func<ValueTask>? onStart = null)
        {
            this._onStart = onStart;
        }

        public event AsyncEventHandler<PlayerConnectedEventArgs>? PlayerConnected;

        public int StartCallCount { get; private set; }

        public int StopCallCount { get; private set; }

        public ValueTask AcceptAsync(Player player)
            => this.PlayerConnected.SafeInvokeAsync(new PlayerConnectedEventArgs(player));

        public ValueTask StartAsync()
        {
            this.StartCallCount++;
            return this._onStart is not null ? this._onStart() : ValueTask.CompletedTask;
        }

        public void Stop()
        {
            this.StopCallCount++;
        }
    }

    private sealed class ControlledDisconnectPlayer : Player
    {
        private readonly TaskCompletionSource? _disconnectEntered;
        private readonly TaskCompletionSource? _releaseDisconnect;
        private int _internalDisconnectCount;

        public ControlledDisconnectPlayer(
            IGameContext gameContext,
            TaskCompletionSource? disconnectEntered = null,
            TaskCompletionSource? releaseDisconnect = null)
            : base(gameContext)
        {
            this._disconnectEntered = disconnectEntered;
            this._releaseDisconnect = releaseDisconnect;
        }

        public int InternalDisconnectCount => Volatile.Read(ref this._internalDisconnectCount);

        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => new EmptyViewContainer();

        protected override async ValueTask InternalDisconnectAsync()
        {
            Interlocked.Increment(ref this._internalDisconnectCount);
            this._disconnectEntered?.TrySetResult();
            if (this._releaseDisconnect is not null)
            {
                await this._releaseDisconnect.Task.ConfigureAwait(false);
            }

            await base.InternalDisconnectAsync().ConfigureAwait(false);
        }
    }

    private sealed class EmptyViewContainer : ICustomPlugInContainer<IViewPlugIn>
    {
        private static readonly ConcurrentDictionary<Type, IViewPlugIn> Views = new();

        public T GetPlugIn<T>()
            where T : class, IViewPlugIn
            => (T)Views.GetOrAdd(typeof(T), static _ => new Mock<T>().Object);
    }
}
