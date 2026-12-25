// <copyright file="HotPathAllocationAndSnapshotTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Buffers;
using System.Collections.Concurrent;
using System.Reflection;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.GameServer.MessageHandler;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>
/// Unit tests verifying cached observer snapshots, allocation-free logging scopes,
/// and state-passing persistence dispatch.
/// </summary>
[TestFixture]
public class HotPathAllocationAndSnapshotTests
{
    private const byte TestPacketKey = 0xFA;

    /// <summary>
    /// Verifies that fixed-arity and params <see cref="LoggerExtensions.BeginScope"/> overloads emit
    /// identical structured key-value entries.
    /// </summary>
    [Test]
    public void LoggerExtensionsBeginScopePreservesEntriesAcrossArities()
    {
        var logger = new CapturingLogger();

        using (GameLogic.LoggerExtensions.BeginScope(logger, ("A", 1)))
        using (logger.BeginScope(("B", 2), ("C", 3)))
        using (logger.BeginScope(("D", 4), ("E", 5), ("F", 6)))
        using (logger.BeginScope(("G", 7), ("H", 8), ("I", 9), ("J", 10)))
        using (logger.BeginScope(("K", 11), ("L", 12), ("M", 13), ("N", 14), ("O", 15)))
        {
            Assert.That(logger.CapturedScopes.Count, Is.EqualTo(5));
        }

        Assert.That(
            ToPairs(logger.CapturedScopes[0]),
            Is.EqualTo(new[] { new KeyValuePair<string, object>("A", 1) }));
        Assert.That(
            ToPairs(logger.CapturedScopes[1]),
            Is.EqualTo(new[]
            {
                new KeyValuePair<string, object>("B", 2),
                new KeyValuePair<string, object>("C", 3),
            }));
        Assert.That(
            ToPairs(logger.CapturedScopes[2]),
            Is.EqualTo(new[]
            {
                new KeyValuePair<string, object>("D", 4),
                new KeyValuePair<string, object>("E", 5),
                new KeyValuePair<string, object>("F", 6),
            }));
        Assert.That(
            ToPairs(logger.CapturedScopes[3]),
            Is.EqualTo(new[]
            {
                new KeyValuePair<string, object>("G", 7),
                new KeyValuePair<string, object>("H", 8),
                new KeyValuePair<string, object>("I", 9),
                new KeyValuePair<string, object>("J", 10),
            }));
        Assert.That(
            ToPairs(logger.CapturedScopes[4]),
            Is.EqualTo(new[]
            {
                new KeyValuePair<string, object>("K", 11),
                new KeyValuePair<string, object>("L", 12),
                new KeyValuePair<string, object>("M", 13),
                new KeyValuePair<string, object>("N", 14),
                new KeyValuePair<string, object>("O", 15),
            }));
    }

    /// <summary>
    /// Verifies that single-entry and four-entry <see cref="LoggerExtensions.BeginScope"/> calls
    /// do not allocate when logging is disabled.
    /// </summary>
    [Test]
    public void LoggerExtensionsFixedArityBeginScopeDoesNotAllocateWithNullLogger()
    {
        ILogger logger = NullLogger.Instance;
        object serverId = (byte)1;
        object conn = new object();

        // Warm up JIT and tiered compilation before measuring allocations.
        _ = MeasureScopeAllocations(logger, serverId, conn, 100);

        var allocated = MeasureScopeAllocations(logger, serverId, conn, 1000);
        Assert.That(allocated, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that <see cref="RemotePlayer"/> and <see cref="PacketHandlerPlugInContainer{THandler}"/>
    /// propagate structured logging scopes, cache steady-state scope state, and refresh on account or
    /// character changes.
    /// </summary>
    [Test]
    public async Task RemotePlayerAndPacketHandlerPropagateAndCacheStructuredScopesAsync()
    {
        var loggerFactory = new CapturingLoggerFactory();
        var plugInManager = new PlugInManager(null, loggerFactory, null, null);
        plugInManager.RegisterPlugIn<IPacketHandlerPlugIn, RecordingPacketHandler>();

        var gameConfig = new Mock<GameConfiguration>();
        gameConfig.SetupAllProperties();
        var gameContext = new Mock<IGameServerContext>();
        gameContext.Setup(c => c.Id).Returns((byte)7);
        gameContext.Setup(c => c.Configuration).Returns(gameConfig.Object);
        gameContext.Setup(c => c.LoggerFactory).Returns(loggerFactory);
        gameContext.Setup(c => c.PlugInManager).Returns(plugInManager);
        gameContext.Setup(c => c.PersistenceContextProvider).Returns(new InMemoryPersistenceContextProvider());
        gameContext.Setup(c => c.TimeProvider).Returns(TimeProvider.System);

        var connection = new Mock<IConnection>();
        var clientVersion = new ClientVersion(6, 3, ClientLanguage.English);
        await using var remotePlayer = new RemotePlayer(gameContext.Object, connection.Object, clientVersion);

        var account1 = new Account { LoginName = "alice" };
        remotePlayer.Account = account1;
        var character1 = new Character { Name = "AliceChar" };
        SetSelectedCharacter(remotePlayer, character1);

        var packet = new ReadOnlySequence<byte>(new byte[] { 0xC1, 0x04, TestPacketKey, 0x00 });
        var packetReceivedMethod = typeof(RemotePlayer).GetMethod(
            "PacketReceivedAsync",
            BindingFlags.Instance | BindingFlags.NonPublic)!;

        await ((ValueTask)packetReceivedMethod.Invoke(remotePlayer, [packet])!).ConfigureAwait(false);
        await ((ValueTask)packetReceivedMethod.Invoke(remotePlayer, [packet])!).ConfigureAwait(false);

        var playerLogger = loggerFactory.GetLogger(typeof(Player).FullName!);
        var containerLogger = loggerFactory.GetLogger(typeof(MainPacketHandlerPlugInContainer).FullName!);

        var packetScopes = playerLogger.CapturedScopes
            .Where(s => s is IReadOnlyList<KeyValuePair<string, object>> list && list.Count == 4)
            .ToList();
        Assert.That(packetScopes.Count, Is.EqualTo(2));
        Assert.That(packetScopes[1], Is.SameAs(packetScopes[0]));

        var firstPairs = ToPairs(packetScopes[0]);
        Assert.That(firstPairs, Is.EqualTo(new[]
        {
            new KeyValuePair<string, object>("GameServer", (byte)7),
            new KeyValuePair<string, object>("Connection", connection.Object),
            new KeyValuePair<string, object>("Account", "alice"),
            new KeyValuePair<string, object>("Character", "AliceChar"),
        }));

        var eventScopes = containerLogger.CapturedScopes
            .Where(s => s is IReadOnlyList<KeyValuePair<string, object>> list
                && list.Count == 1
                && list[0].Key == "EventId")
            .ToList();
        Assert.That(eventScopes.Count, Is.EqualTo(2));
        Assert.That(eventScopes[1], Is.SameAs(eventScopes[0]));
        Assert.That(
            ToPairs(eventScopes[0]),
            Is.EqualTo(new[] { new KeyValuePair<string, object>("EventId", nameof(RecordingPacketHandler)) }));

        // Mutating account and selected character must refresh the cached scope array.
        remotePlayer.Account = new Account { LoginName = "bob" };
        SetSelectedCharacter(remotePlayer, new Character { Name = "BobChar" });

        await ((ValueTask)packetReceivedMethod.Invoke(remotePlayer, [packet])!).ConfigureAwait(false);

        var refreshedScopes = playerLogger.CapturedScopes
            .Where(s => s is IReadOnlyList<KeyValuePair<string, object>> list && list.Count == 4)
            .ToList();
        Assert.That(refreshedScopes.Count, Is.EqualTo(3));
        Assert.That(refreshedScopes[2], Is.Not.SameAs(refreshedScopes[0]));
        Assert.That(ToPairs(refreshedScopes[2]), Is.EqualTo(new[]
        {
            new KeyValuePair<string, object>("GameServer", (byte)7),
            new KeyValuePair<string, object>("Connection", connection.Object),
            new KeyValuePair<string, object>("Account", "bob"),
            new KeyValuePair<string, object>("Character", "BobChar"),
        }));
    }

    /// <summary>
    /// Verifies that <see cref="PacketHandlerPlugInContainer{THandler}.HandlePacketAsync(Player, Memory{byte}, THandler?)"/>
    /// retries dispatch when <see cref="Player.TradingPartner"/> changes before the lock is acquired.
    /// </summary>
    [Test]
    public async Task PacketHandlerRetriesDispatchWhenTradingPartnerChangesAsync()
    {
        var playerA = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var playerB = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        playerA.TradingPartner = playerB;
        playerB.TradingPartner = playerA;

        var plugInManager = new PlugInManager(null, new NullLoggerFactory(), null, null);
        var clientVersionProvider = new Mock<IClientVersionProvider>();
        clientVersionProvider.Setup(p => p.ClientVersion).Returns(new ClientVersion(6, 3, ClientLanguage.English));
        using var container = new TestPacketHandlerContainer(
            clientVersionProvider.Object,
            plugInManager,
            new NullLoggerFactory());

        var handler = new RecordingPacketHandler();
        var lockAcquired = new TaskCompletionSource();
        var releaseLock = new TaskCompletionSource();

        // Hold playerA's persistence lock on an independent flow so dispatch blocks before checking TradingPartner.
        var blocker = Task.Run(() => playerA.RunPersistenceExclusiveAsync(async () =>
        {
            lockAcquired.SetResult();
            await releaseLock.Task.ConfigureAwait(false);
        }).AsTask());

        await lockAcquired.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var packet = new Memory<byte>(new byte[] { 0xC1, 0x04, TestPacketKey, 0x01 });
        var dispatchTask = Task.Run(() => container.DispatchAsync(playerA, packet, handler).AsTask());

        // Cancel the trade while dispatch is waiting for the lock.
        await Task.Delay(30).ConfigureAwait(false);
        playerA.TradingPartner = null;
        playerB.TradingPartner = null;
        releaseLock.SetResult();

        await blocker.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await dispatchTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(handler.InvocationCount, Is.EqualTo(1));
        Assert.That(handler.ObservedTradingPartner, Is.Null);
    }

    /// <summary>
    /// Verifies state-passing persistence lock overloads return results and preserve two-player ordering.
    /// </summary>
    [Test]
    public async Task StatePassingPersistenceLockOverloadsReturnResultAndOrderParticipantsAsync()
    {
        var playerA = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var playerB = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var singleResult = await playerA.RunPersistenceExclusiveAsync(
            41,
            static state => ValueTask.FromResult(state + 1)).ConfigureAwait(false);
        Assert.That(singleResult, Is.EqualTo(42));

        var pairResult = await playerB.RunWithParticipantAsync(
            playerA,
            "ok",
            static state => ValueTask.FromResult(state + "!")).ConfigureAwait(false);
        Assert.That(pairResult, Is.EqualTo("ok!"));
    }

    /// <summary>
    /// Verifies that <see cref="Player.GetObserversAsync"/> reuses the cached snapshot across calls
    /// and invalidates it when <see cref="Player.AddObserverAsync"/> or
    /// <see cref="Player.RemoveObserverAsync"/> modifies membership.
    /// </summary>
    [Test]
    public async Task PlayerObserverSnapshotCachesAndInvalidatesOnMembershipChangesAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var observer1 = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var observer2 = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        var initial1 = await player.GetObserversAsync().ConfigureAwait(false);
        var initial2 = await player.GetObserversAsync().ConfigureAwait(false);
        Assert.That(initial1, Is.EqualTo(new IWorldObserver[] { player }));
        Assert.That(initial2, Is.SameAs(initial1));

        await player.AddObserverAsync(observer1).ConfigureAwait(false);
        var afterAdd1 = await player.GetObserversAsync().ConfigureAwait(false);
        var afterAdd1Repeat = await player.GetObserversAsync().ConfigureAwait(false);
        Assert.That(afterAdd1, Is.Not.SameAs(initial1));
        Assert.That(afterAdd1, Is.EquivalentTo(new IWorldObserver[] { player, observer1 }));
        Assert.That(afterAdd1Repeat, Is.SameAs(afterAdd1));

        // Re-adding an existing observer must not invalidate the cached snapshot.
        await player.AddObserverAsync(observer1).ConfigureAwait(false);
        var afterDuplicateAdd = await player.GetObserversAsync().ConfigureAwait(false);
        Assert.That(afterDuplicateAdd, Is.SameAs(afterAdd1));

        await player.AddObserverAsync(observer2).ConfigureAwait(false);
        var afterAdd2 = await player.GetObserversAsync().ConfigureAwait(false);
        Assert.That(afterAdd2, Is.Not.SameAs(afterAdd1));
        Assert.That(afterAdd2, Is.EquivalentTo(new IWorldObserver[] { player, observer1, observer2 }));

        await player.RemoveObserverAsync(observer1).ConfigureAwait(false);
        var afterRemove1 = await player.GetObserversAsync().ConfigureAwait(false);
        Assert.That(afterRemove1, Is.Not.SameAs(afterAdd2));
        Assert.That(afterRemove1, Is.EquivalentTo(new IWorldObserver[] { player, observer2 }));

        await player.RemoveObserverAsync(observer2).ConfigureAwait(false);
        await player.RemoveObserverAsync(player).ConfigureAwait(false);
        var afterRemoveAll = await player.GetObserversAsync().ConfigureAwait(false);
        Assert.That(afterRemoveAll, Is.Empty);
    }

    /// <summary>
    /// Verifies <see cref="ObservableExtensions.ForEachWorldObserverAsync{TViewPlugIn}"/> filtering and
    /// closed-writer error handling, and <see cref="ObservableExtensions.GetObservingWithIdAsync{TObserving}"/>
    /// lookup for both cached and non-cached observables.
    /// </summary>
    [Test]
    public async Task ObservableExtensionsForEachWorldObserverAndGetObservingWithIdWorkAsExpectedAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.Id = 10;

        var failingObserver = CreateObserverWithPlugIn(20, throwClosedWriter: true, out _);
        var healthyObserver = CreateObserverWithPlugIn(30, throwClosedWriter: false, out var healthyInvocations);

        await player.AddObserverAsync(player).ConfigureAwait(false);
        await player.AddObserverAsync(failingObserver).ConfigureAwait(false);
        await player.AddObserverAsync(healthyObserver).ConfigureAwait(false);

        await player.ForEachWorldObserverAsync<ITestViewPlugIn>(
            static plugIn => plugIn.NotifyAsync(),
            includeThis: false).ConfigureAwait(false);

        Assert.That(healthyInvocations.Count, Is.EqualTo(1));

        var foundHealthy = await player.GetObservingWithIdAsync<TestIdentifiableObserver>(30).ConfigureAwait(false);
        var foundSelf = await player.GetObservingPlayerWithIdAsync(10).ConfigureAwait(false);
        var missing = await player.GetObservingWithIdAsync<TestIdentifiableObserver>(99).ConfigureAwait(false);

        Assert.That(foundHealthy, Is.SameAs(healthyObserver));
        Assert.That(foundSelf, Is.SameAs(player));
        Assert.That(missing, Is.Null);

        // Verify fallback locked-set path for non-Player, non-NPC IObservable implementations.
        var customObservable = new CustomObservable();
        customObservable.Observers.Add(healthyObserver);
        var foundInCustom = await customObservable
            .GetObservingWithIdAsync<TestIdentifiableObserver>(30)
            .ConfigureAwait(false);
        Assert.That(foundInCustom, Is.SameAs(healthyObserver));
    }

    private static long MeasureScopeAllocations(ILogger logger, object serverId, object conn, int iterations)
    {
        var before = GC.GetAllocatedBytesForCurrentThread();
        for (var i = 0; i < iterations; i++)
        {
            using var single = GameLogic.LoggerExtensions.BeginScope(logger, ("EventId", "TestHandler"));
            using var quad = logger.BeginScope(
                ("GameServer", serverId),
                ("Connection", conn),
                ("Account", "acct"),
                ("Character", "hero"));
        }

        return GC.GetAllocatedBytesForCurrentThread() - before;
    }

    private static KeyValuePair<string, object>[] ToPairs(object scopeState)
    {
        return ((IEnumerable<KeyValuePair<string, object>>)scopeState).ToArray();
    }

    private static void SetSelectedCharacter(Player player, Character character)
    {
        var field = typeof(Player).GetField("_selectedCharacter", BindingFlags.Instance | BindingFlags.NonPublic)!;
        field.SetValue(player, character);
    }

    private static TestIdentifiableObserver CreateObserverWithPlugIn(
        ushort id,
        bool throwClosedWriter,
        out List<int> invocations)
    {
        var localInvocations = new List<int>();
        invocations = localInvocations;
        var plugIn = new TestViewPlugIn(() =>
        {
            if (throwClosedWriter)
            {
                throw new InvalidOperationException("Writing is not allowed after writer was completed.");
            }

            localInvocations.Add(1);
            return ValueTask.CompletedTask;
        });

        var container = new Mock<ICustomPlugInContainer<IViewPlugIn>>();
        container.Setup(c => c.GetPlugIn<ITestViewPlugIn>()).Returns(plugIn);
        return new TestIdentifiableObserver(id, container.Object);
    }

    private interface ITestViewPlugIn : IViewPlugIn
    {
        ValueTask NotifyAsync();
    }

    private sealed class TestViewPlugIn : ITestViewPlugIn
    {
        private readonly Func<ValueTask> _callback;

        public TestViewPlugIn(Func<ValueTask> callback)
        {
            this._callback = callback;
        }

        public ValueTask NotifyAsync() => this._callback();
    }

    private sealed class TestIdentifiableObserver : IWorldObserver, IIdentifiable
    {
        public TestIdentifiableObserver(ushort id, ICustomPlugInContainer<IViewPlugIn> viewPlugIns)
        {
            this.Id = id;
            this.ViewPlugIns = viewPlugIns;
        }

        public ushort Id { get; set; }

        public ICustomPlugInContainer<IViewPlugIn> ViewPlugIns { get; }

        public ILogger Logger => NullLogger.Instance;
    }

    private sealed class CustomObservable : IObservable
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

    private sealed class TestPacketHandlerContainer : PacketHandlerPlugInContainer<IPacketHandlerPlugIn>
    {
        public TestPacketHandlerContainer(
            IClientVersionProvider clientVersionProvider,
            PlugInManager manager,
            ILoggerFactory loggerFactory)
            : base(clientVersionProvider, manager, loggerFactory)
        {
        }

        public ValueTask DispatchAsync(Player player, Memory<byte> packet, IPacketHandlerPlugIn handler)
            => this.HandlePacketAsync(player, packet, handler);
    }

    [MinimumClient(1, 0, ClientLanguage.Invariant)]
    private sealed class RecordingPacketHandler : IPacketHandlerPlugIn
    {
        public int InvocationCount { get; private set; }

        public ITrader? ObservedTradingPartner { get; private set; }

        public byte Key => TestPacketKey;

        public bool IsEncryptionExpected => false;

        public ValueTask HandlePacketAsync(Player player, Memory<byte> packet)
        {
            this.InvocationCount++;
            this.ObservedTradingPartner = player.TradingPartner;
            return ValueTask.CompletedTask;
        }
    }

    private sealed class CapturingLoggerFactory : ILoggerFactory
    {
        private readonly ConcurrentDictionary<string, CapturingLogger> _loggers = new();

        public CapturingLogger GetLogger(string categoryName)
            => this._loggers.GetOrAdd(categoryName, static _ => new CapturingLogger());

        public void AddProvider(ILoggerProvider provider)
        {
        }

        public ILogger CreateLogger(string categoryName) => this.GetLogger(categoryName);

        public void Dispose()
        {
        }
    }

    private sealed class CapturingLogger : ILogger
    {
        public List<object> CapturedScopes { get; } = new();

        public IDisposable BeginScope<TState>(TState state)
            where TState : notnull
        {
            this.CapturedScopes.Add(state);
            return NullScope.Instance;
        }

        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(
            LogLevel logLevel,
            EventId eventId,
            TState state,
            Exception? exception,
            Func<TState, Exception?, string> formatter)
        {
        }

        private sealed class NullScope : IDisposable
        {
            public static readonly NullScope Instance = new();

            public void Dispose()
            {
            }
        }
    }
}
