// <copyright file="BroadcastIsolationTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections.Concurrent;
using System.Collections.Immutable;
using System.Diagnostics;
using System.Threading;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;
using BasicModel = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>
/// Regression tests verifying slow and faulting recipient isolation in AOI and guild broadcasts.
/// </summary>
[TestFixture]
public class BroadcastIsolationTests
{
    /// <summary>
    /// Verifies that 19 healthy observers complete immediately without waiting on a 200 ms stalled observer.
    /// </summary>
    [Test]
    public async Task ForEachObservingAsync_SlowObserverDoesNotStallHealthyObserversAsync()
    {
        const int healthyCount = 19;
        var observable = new TestObservable();
        var slowObserver = new TestWorldObserver(0);
        var healthyObservers = Enumerable.Range(1, healthyCount).Select(id => new TestWorldObserver(id)).ToArray();

        observable.Observers.Add(slowObserver);
        foreach (var healthy in healthyObservers)
        {
            observable.Observers.Add(healthy);
        }

        var slowStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseSlow = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var allHealthyCompleted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var healthyDoneCount = 0;

        var stopwatch = Stopwatch.StartNew();
        var broadcastTask = observable.ForEachObservingAsync<TestWorldObserver>(
            observer =>
            {
                if (observer.Id == 0)
                {
                    slowStarted.TrySetResult();
                    return new ValueTask(WaitForSlowReleaseAsync(releaseSlow.Task));
                }

                if (Interlocked.Increment(ref healthyDoneCount) == healthyCount)
                {
                    allHealthyCompleted.TrySetResult();
                }

                return ValueTask.CompletedTask;
            },
            includeThis: true).AsTask();

        await slowStarted.Task.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
        await allHealthyCompleted.Task.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
        var healthyElapsedMs = stopwatch.ElapsedMilliseconds;

        Assert.That(healthyDoneCount, Is.EqualTo(healthyCount));
        Assert.That(broadcastTask.IsCompleted, Is.False);
        Assert.That(healthyElapsedMs, Is.LessThan(150));

        releaseSlow.TrySetResult();
        await broadcastTask.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that throwing, faulted, and disposed observers do not abort delivery to 19 healthy observers.
    /// </summary>
    [Test]
    public async Task ForEachObservingAsync_FaultingAndDisposedObserversDoNotAbortHealthyPeersAsync()
    {
        const int healthyCount = 19;
        var observable = new TestObservable();
        var syncThrowing = new TestWorldObserver(0);
        var asyncFaulting = new TestWorldObserver(1);
        var disposedObserver = new TestWorldObserver(2);
        var healthyObservers = Enumerable.Range(10, healthyCount).Select(id => new TestWorldObserver(id)).ToArray();

        observable.Observers.Add(syncThrowing);
        observable.Observers.Add(asyncFaulting);
        observable.Observers.Add(disposedObserver);
        foreach (var healthy in healthyObservers)
        {
            observable.Observers.Add(healthy);
        }

        var delivered = new ConcurrentBag<int>();

        await observable.ForEachObservingAsync<TestWorldObserver>(
            observer =>
            {
                if (observer.Id == 0)
                {
                    throw new InvalidOperationException("Sync observer fault");
                }

                if (observer.Id == 1)
                {
                    return FaultAsync();
                }

                if (observer.Id == 2)
                {
                    throw new ObjectDisposedException("DisposedObserver");
                }

                delivered.Add(observer.Id);
                return ValueTask.CompletedTask;
            },
            includeThis: true).ConfigureAwait(false);

        Assert.That(delivered.Count, Is.EqualTo(healthyCount));
        Assert.That(syncThrowing.RecordingLogger.ErrorCount, Is.EqualTo(1));
        Assert.That(asyncFaulting.RecordingLogger.ErrorCount, Is.EqualTo(1));
        Assert.That(disposedObserver.RecordingLogger.ErrorCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that synchronous observer completions preserve snapshot ordering and includeThis filtering.
    /// </summary>
    [Test]
    public async Task ForEachObservingAsync_SynchronousCompletionsPreserveSnapshotOrderAsync()
    {
        var selfObserver = new TestSelfObservableObserver(0);
        var peers = Enumerable.Range(1, 5).Select(id => new TestWorldObserver(id)).ToArray();

        selfObserver.Observers.Add(selfObserver);
        foreach (var peer in peers)
        {
            selfObserver.Observers.Add(peer);
        }

        var withoutSelfOrder = new List<int>();
        await selfObserver.ForEachObservingAsync<TestWorldObserver>(
            observer =>
            {
                withoutSelfOrder.Add(observer.Id);
                return ValueTask.CompletedTask;
            },
            includeThis: false).ConfigureAwait(false);

        Assert.That(withoutSelfOrder, Is.EqualTo(new[] { 1, 2, 3, 4, 5 }));

        var withSelfOrder = new List<int>();
        await selfObserver.ForEachObservingAsync<TestWorldObserver>(
            observer =>
            {
                withSelfOrder.Add(observer.Id);
                return ValueTask.CompletedTask;
            },
            includeThis: true).ConfigureAwait(false);

        Assert.That(withSelfOrder, Is.EqualTo(new[] { 0, 1, 2, 3, 4, 5 }));
    }

    /// <summary>
    /// Verifies that <see cref="ObservableExtensions.ForEachWorldObserverAsync{TViewPlugIn}"/> isolates
    /// slow and faulting observers so healthy peers complete without waiting on stalled recipients.
    /// </summary>
    [Test]
    public async Task ForEachWorldObserverAsync_SlowAndFaultingObserversDoNotStallHealthyPeersAsync()
    {
        const int healthyCount = 10;
        var observable = new TestObservable();
        var slowStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseSlow = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var allHealthyDone = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var healthyDoneCount = 0;

        var slowObserver = new TestWorldObserver(
            0,
            new SinglePlugInContainer(new TestBroadcastViewPlugIn(() =>
            {
                slowStarted.TrySetResult();
                return new ValueTask(WaitForSlowReleaseAsync(releaseSlow.Task));
            })));
        var throwingObserver = new TestWorldObserver(
            1,
            new SinglePlugInContainer(new TestBroadcastViewPlugIn(() => throw new InvalidOperationException("View fault"))));

        observable.Observers.Add(slowObserver);
        observable.Observers.Add(throwingObserver);
        for (var i = 0; i < healthyCount; i++)
        {
            observable.Observers.Add(new TestWorldObserver(
                10 + i,
                new SinglePlugInContainer(new TestBroadcastViewPlugIn(() =>
                {
                    if (Interlocked.Increment(ref healthyDoneCount) == healthyCount)
                    {
                        allHealthyDone.TrySetResult();
                    }

                    return ValueTask.CompletedTask;
                }))));
        }

        var broadcastTask = observable.ForEachWorldObserverAsync<ITestBroadcastViewPlugIn>(
            view => view.DeliverAsync(),
            includeThis: true).AsTask();

        await slowStarted.Task.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
        await allHealthyDone.Task.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
        Assert.That(healthyDoneCount, Is.EqualTo(healthyCount));
        Assert.That(broadcastTask.IsCompleted, Is.False);
        Assert.That(throwingObserver.RecordingLogger.ErrorCount, Is.EqualTo(1));

        releaseSlow.TrySetResult();
        await broadcastTask.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that faulting, disposed, and slow guild members do not abort or stall delivery to peers.
    /// </summary>
    [Test]
    public async Task ForEachGuildPlayerAsync_FaultingAndSlowMembersDoNotAbortOrStallPeersAsync()
    {
        const uint guildId = 42;
        const int healthyCount = 5;
        var context = CreateGameServerContext(new Mock<IGuildServer>());

        var syncThrowing = await CreateGuildPlayerAsync(context, guildId).ConfigureAwait(false);
        var asyncFaulting = await CreateGuildPlayerAsync(context, guildId).ConfigureAwait(false);
        var disposedMember = await CreateGuildPlayerAsync(context, guildId).ConfigureAwait(false);
        var slowMember = await CreateGuildPlayerAsync(context, guildId).ConfigureAwait(false);
        var healthyMembers = new List<Player>(healthyCount);
        for (var i = 0; i < healthyCount; i++)
        {
            healthyMembers.Add(await CreateGuildPlayerAsync(context, guildId).ConfigureAwait(false));
        }

        var releaseSlow = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var allHealthyDone = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var delivered = new ConcurrentBag<Player>();

        var broadcastTask = context.ForEachGuildPlayerAsync(
            guildId,
            player =>
            {
                if (ReferenceEquals(player, syncThrowing))
                {
                    throw new InvalidOperationException("Guild sync fault");
                }

                if (ReferenceEquals(player, asyncFaulting))
                {
                    return FaultTaskAsync();
                }

                if (ReferenceEquals(player, disposedMember))
                {
                    throw new ObjectDisposedException("DisposedGuildPlayer");
                }

                if (ReferenceEquals(player, slowMember))
                {
                    return releaseSlow.Task;
                }

                delivered.Add(player);
                if (delivered.Count == healthyCount)
                {
                    allHealthyDone.TrySetResult();
                }

                return Task.CompletedTask;
            }).AsTask();

        await allHealthyDone.Task.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
        Assert.That(delivered.Count, Is.EqualTo(healthyCount));
        Assert.That(broadcastTask.IsCompleted, Is.False);

        releaseSlow.TrySetResult();
        await broadcastTask.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that faulting or slow members in one alliance guild do not abort or stall delivery to other guilds.
    /// </summary>
    [Test]
    public async Task ForEachAlliancePlayerAsync_FaultingAndSlowGuildDoesNotAbortOrStallOtherGuildsAsync()
    {
        const uint guildA = 100;
        const uint guildB = 200;

        var guildServer = new Mock<IGuildServer>();
        guildServer
            .Setup(server => server.GetAllianceGuildsAsync(guildA))
            .ReturnsAsync(ImmutableList.Create(
                new AllianceGuildEntry(guildA, "GuildA", 3, Memory<byte>.Empty),
                new AllianceGuildEntry(guildB, "GuildB", 2, Memory<byte>.Empty)));

        var context = CreateGameServerContext(guildServer);

        var guildAFaulting = await CreateGuildPlayerAsync(context, guildA).ConfigureAwait(false);
        var guildASlow = await CreateGuildPlayerAsync(context, guildA).ConfigureAwait(false);
        var guildAHealthy = await CreateGuildPlayerAsync(context, guildA).ConfigureAwait(false);
        var guildBHealthy1 = await CreateGuildPlayerAsync(context, guildB).ConfigureAwait(false);
        var guildBHealthy2 = await CreateGuildPlayerAsync(context, guildB).ConfigureAwait(false);

        var releaseSlow = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var allHealthyDone = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var delivered = new ConcurrentBag<Player>();

        var broadcastTask = context.ForEachAlliancePlayerAsync(
            guildA,
            player =>
            {
                if (ReferenceEquals(player, guildAFaulting))
                {
                    throw new InvalidOperationException("Alliance sync fault");
                }

                if (ReferenceEquals(player, guildASlow))
                {
                    return releaseSlow.Task;
                }

                delivered.Add(player);
                if (delivered.Count == 3)
                {
                    allHealthyDone.TrySetResult();
                }

                return Task.CompletedTask;
            }).AsTask();

        await allHealthyDone.Task.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
        Assert.That(delivered, Does.Contain(guildAHealthy));
        Assert.That(delivered, Does.Contain(guildBHealthy1));
        Assert.That(delivered, Does.Contain(guildBHealthy2));
        Assert.That(broadcastTask.IsCompleted, Is.False);

        releaseSlow.TrySetResult();
        await broadcastTask.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
    }

    private static async Task WaitForSlowReleaseAsync(Task releaseTask)
    {
        await Task.Delay(200).ConfigureAwait(false);
        await releaseTask.ConfigureAwait(false);
    }

    private static async ValueTask FaultAsync()
    {
        await Task.Yield();
        throw new InvalidOperationException("Async observer fault");
    }

    private static async Task FaultTaskAsync()
    {
        await Task.Yield();
        throw new InvalidOperationException("Guild async fault");
    }

    private static GameServerContext CreateGameServerContext(Mock<IGuildServer> guildServer)
    {
        var gameConfiguration = new BasicModel.GameConfiguration();
        var mapDefinition = new BasicModel.GameMapDefinition
        {
            Number = 0,
            Name = "Lorencia",
            TerrainData = new byte[ushort.MaxValue + 3],
        };
        gameConfiguration.Maps.Add(mapDefinition);

        var mapInitializer = new MapInitializer(
            gameConfiguration,
            new NullLogger<MapInitializer>(),
            NullDropGenerator.Instance,
            null);

        var context = new GameServerContext(
            new BasicModel.GameServerDefinition
            {
                GameConfiguration = gameConfiguration,
                ServerConfiguration = new BasicModel.GameServerConfiguration(),
            },
            guildServer.Object,
            new Mock<IEventPublisher>().Object,
            new Mock<ILoginServer>().Object,
            new Mock<IFriendServer>().Object,
            new InMemoryPersistenceContextProvider(),
            mapInitializer,
            NullLoggerFactory.Instance,
            new PlugInManager([], NullLoggerFactory.Instance, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());

        mapInitializer.PlugInManager = context.PlugInManager;
        mapInitializer.PathFinderPool = context.PathFinderPool;
        return context;
    }

    private static async ValueTask<Player> CreateGuildPlayerAsync(GameServerContext context, uint guildId)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(context).ConfigureAwait(false);
        player.GuildStatus = new GuildMemberStatus(guildId, GuildPosition.NormalMember);
        await context.RegisterGuildMemberAsync(player).ConfigureAwait(false);
        return player;
    }

    private sealed class TestObservable : IObservable
    {
        public ISet<IWorldObserver> Observers { get; } = new HashSet<IWorldObserver>();

        public AsyncReaderWriterLock ObserverLock { get; } = new();

        public ValueTask AddObserverAsync(IWorldObserver observer)
        {
            this.Observers.Add(observer);
            return ValueTask.CompletedTask;
        }

        public ValueTask RemoveObserverAsync(IWorldObserver observer)
        {
            this.Observers.Remove(observer);
            return ValueTask.CompletedTask;
        }
    }

    private class TestWorldObserver : IWorldObserver
    {
        public TestWorldObserver(int id, ICustomPlugInContainer<IViewPlugIn>? viewPlugIns = null)
        {
            this.Id = id;
            this.RecordingLogger = new RecordingLogger();
            this.ViewPlugIns = viewPlugIns ?? new Mock<ICustomPlugInContainer<IViewPlugIn>>().Object;
        }

        public int Id { get; }

        public RecordingLogger RecordingLogger { get; }

        public ILogger Logger => this.RecordingLogger;

        public ICustomPlugInContainer<IViewPlugIn> ViewPlugIns { get; }
    }

    private interface ITestBroadcastViewPlugIn : IViewPlugIn
    {
        ValueTask DeliverAsync();
    }

    private sealed class TestBroadcastViewPlugIn(Func<ValueTask> deliver) : ITestBroadcastViewPlugIn
    {
        public ValueTask DeliverAsync() => deliver();
    }

    private sealed class SinglePlugInContainer(IViewPlugIn plugIn) : ICustomPlugInContainer<IViewPlugIn>
    {
        public T? GetPlugIn<T>()
            where T : class, IViewPlugIn
            => plugIn as T;
    }

    private sealed class TestSelfObservableObserver : TestWorldObserver, IObservable
    {
        public TestSelfObservableObserver(int id)
            : base(id)
        {
        }

        public ISet<IWorldObserver> Observers { get; } = new HashSet<IWorldObserver>();

        public AsyncReaderWriterLock ObserverLock { get; } = new();

        public ValueTask AddObserverAsync(IWorldObserver observer)
        {
            this.Observers.Add(observer);
            return ValueTask.CompletedTask;
        }

        public ValueTask RemoveObserverAsync(IWorldObserver observer)
        {
            this.Observers.Remove(observer);
            return ValueTask.CompletedTask;
        }
    }

    private sealed class RecordingLogger : ILogger
    {
        private int _errorCount;

        public int ErrorCount => Volatile.Read(ref this._errorCount);

        public IDisposable? BeginScope<TState>(TState state)
            where TState : notnull => null;

        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(
            LogLevel logLevel,
            EventId eventId,
            TState state,
            Exception? exception,
            Func<TState, Exception?, string> formatter)
        {
            if (logLevel >= LogLevel.Error)
            {
                Interlocked.Increment(ref this._errorCount);
            }
        }
    }
}
