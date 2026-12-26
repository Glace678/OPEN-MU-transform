// <copyright file="GameServerAdmissionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Buffers;
using System.IO;
using System.IO.Pipelines;
using System.Net;
using System.Net.Sockets;
using System.Threading;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.GameServer.RemoteView.Login;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>
/// Tests TCP game-client admission concurrency, capacity enforcement, disconnect cleanup,
/// and receive fault observation in <see cref="DefaultTcpGameServerListener"/> and <see cref="GameServer"/>.
/// </summary>
[TestFixture]
[NonParallelizable]
public class GameServerAdmissionTests
{
    private static readonly TimeSpan TestTimeout = TimeSpan.FromSeconds(15);

    /// <summary>
    /// Verifies that a stalled login-window flush does not block a second healthy client,
    /// while <c>MaximumPlayers</c> remains enforced and a failed flush frees its reserved slot.
    /// </summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task SlowLoginWindowFlushDoesNotBlockSecondClientAndStillEnforcesMaximumPlayersAsync()
    {
        using var timeout = new CancellationTokenSource(TestTimeout);
        var stateObserver = new Mock<IGameServerStateObserver>();
        var (server, listener, restoreEnv) = await CreateStartedServerAsync(
            maximumPlayers: 2,
            stateObserver.Object,
            NullLoggerFactory.Instance).ConfigureAwait(false);

        var stalledOutput = new BlockingFlushPipeWriter(new Pipe().Writer);
        var secondOutputPipe = new Pipe();
        var fourthOutputPipe = new Pipe();
        using var first = CreatePipeConnection(stalledOutput);
        using var second = CreatePipeConnection(secondOutputPipe.Writer);
        using var third = CreatePipeConnection(new Pipe().Writer);
        using var fourth = CreatePipeConnection(fourthOutputPipe.Writer);

        try
        {
            var firstAccept = listener.OnClientAcceptedAsync(new ClientAcceptedEventArgs(first)).AsTask();
            await stalledOutput.Flushing.WaitAsync(timeout.Token).ConfigureAwait(false);
            Assert.That(server.Context.PlayerCount, Is.EqualTo(1));

            // A healthy client must complete admission and receive the login window while client 1 is stalled.
            await listener.OnClientAcceptedAsync(new ClientAcceptedEventArgs(second))
                .AsTask()
                .WaitAsync(timeout.Token)
                .ConfigureAwait(false);
            Assert.That(firstAccept.IsCompleted, Is.False, "Client 1 should still be stalled on its flush.");
            Assert.That(server.Context.PlayerCount, Is.EqualTo(2));
            await AssertLoginWindowReceivedAsync(secondOutputPipe.Reader, timeout.Token).ConfigureAwait(false);

            // MaximumPlayers (2) must still reject a third client while client 1 holds its reserved slot.
            await listener.OnClientAcceptedAsync(new ClientAcceptedEventArgs(third))
                .AsTask()
                .WaitAsync(timeout.Token)
                .ConfigureAwait(false);
            Assert.That(third.Connected, Is.False, "Client exceeding MaximumPlayers must be disconnected.");
            Assert.That(server.Context.PlayerCount, Is.EqualTo(2));

            // Failing client 1's login-window flush must release its slot cleanly.
            stalledOutput.Fail(new IOException("Injected login window flush failure."));
            await firstAccept.WaitAsync(timeout.Token).ConfigureAwait(false);
            Assert.That(first.Connected, Is.False, "Failed login window client must be disconnected.");
            Assert.That(server.Context.PlayerCount, Is.EqualTo(1));
            stateObserver.Verify(o => o.CurrentConnectionsChanged(server.Id, 1), Times.AtLeastOnce);

            // A new client can now claim the released slot and receive its login window.
            await listener.OnClientAcceptedAsync(new ClientAcceptedEventArgs(fourth))
                .AsTask()
                .WaitAsync(timeout.Token)
                .ConfigureAwait(false);
            Assert.That(server.Context.PlayerCount, Is.EqualTo(2));
            await AssertLoginWindowReceivedAsync(fourthOutputPipe.Reader, timeout.Token).ConfigureAwait(false);
        }
        finally
        {
            stalledOutput.Fail(new IOException("Test cleanup."));
            await server.ShutdownAsync().ConfigureAwait(false);
            restoreEnv();
        }
    }

    /// <summary>
    /// Verifies that faults from <see cref="IConnection.BeginReceiveAsync"/> are observed and logged,
    /// and that disconnecting a connection updates the state observer with the decremented count.
    /// </summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task BeginReceiveFaultIsLoggedAndDisconnectNotifiesObserverWithDecrementedCountAsync()
    {
        using var timeout = new CancellationTokenSource(TestTimeout);
        var errorLogged = new TaskCompletionSource<Exception>(TaskCreationOptions.RunContinuationsAsynchronously);
        var loggerFactory = new ErrorCapturingLoggerFactory(errorLogged);
        var stateObserver = new Mock<IGameServerStateObserver>();
        var (server, listener, restoreEnv) = await CreateStartedServerAsync(
            maximumPlayers: 2,
            stateObserver.Object,
            loggerFactory).ConfigureAwait(false);

        var expectedFault = new InvalidOperationException("Injected receive loop fault.");
        var connection = new FaultingReceiveConnection(expectedFault);

        try
        {
            await listener.OnClientAcceptedAsync(new ClientAcceptedEventArgs(connection))
                .AsTask()
                .WaitAsync(timeout.Token)
                .ConfigureAwait(false);

            var loggedException = await errorLogged.Task.WaitAsync(timeout.Token).ConfigureAwait(false);
            Assert.That(loggedException, Is.SameAs(expectedFault));
            Assert.That(server.Context.PlayerCount, Is.EqualTo(1));

            await connection.DisconnectAsync().ConfigureAwait(false);
            Assert.That(server.Context.PlayerCount, Is.Zero);
            stateObserver.Verify(o => o.CurrentConnectionsChanged(server.Id, 0), Times.Once);
        }
        finally
        {
            await server.ShutdownAsync().ConfigureAwait(false);
            restoreEnv();
        }
    }

    private static async Task<(GameServer Server, DefaultTcpGameServerListener Listener, Action RestoreEnv)>
        CreateStartedServerAsync(
            short maximumPlayers,
            IGameServerStateObserver stateObserver,
            ILoggerFactory listenerLoggerFactory)
    {
        ClientVersionResolver.Register(
            [1, 0, 4, 0, 4],
            new ClientVersion(6, 3, ClientLanguage.English));
        var persistence = new InMemoryPersistenceContextProvider();
        var serverDef = CreateServerDefinition(persistence, maximumPlayers);
        var plugInManager = new PlugInManager([], NullLoggerFactory.Instance, null, null);
        plugInManager.RegisterPlugIn<IViewPlugIn, ShowLoginWindowPlugIn>();
        var server = new GameServer(
            serverDef,
            Mock.Of<IGuildServer>(),
            Mock.Of<IEventPublisher>(),
            Mock.Of<ILoginServer>(),
            persistence,
            Mock.Of<IFriendServer>(),
            NullLoggerFactory.Instance,
            plugInManager,
            new ConfigurationChangeMediator());

        var endpoint = CreateEndpoint(GetAvailableLoopbackPort());
        var addressResolver = new Mock<IIpAddressResolver>();
        addressResolver.Setup(r => r.ResolveIPv4Async()).ReturnsAsync(IPAddress.Loopback);
        var listener = new DefaultTcpGameServerListener(
            endpoint,
            server.CreateServerInfo(),
            server.Context,
            stateObserver,
            addressResolver.Object,
            listenerLoggerFactory);
        server.AddListener(listener);

        var bindSetting = ListenerAddressResolver.EnvironmentVariableName;
        var originalBindAddress = Environment.GetEnvironmentVariable(bindSetting);
        Environment.SetEnvironmentVariable(bindSetting, IPAddress.Loopback.ToString());
        try
        {
            await server.StartAsync().ConfigureAwait(false);
            Assert.That(server.ServerState, Is.EqualTo(ServerState.Started));
            return (server, listener, () => Environment.SetEnvironmentVariable(bindSetting, originalBindAddress));
        }
        catch
        {
            Environment.SetEnvironmentVariable(bindSetting, originalBindAddress);
            await server.ShutdownAsync().ConfigureAwait(false);
            throw;
        }
    }

    private static GameServerDefinition CreateServerDefinition(
        InMemoryPersistenceContextProvider persistence,
        short maximumPlayers)
    {
        using var context = persistence.CreateNewContext();
        var gameConfig = context.CreateNew<GameConfiguration>();
        var serverConfig = context.CreateNew<GameServerConfiguration>();
        serverConfig.MaximumPlayers = maximumPlayers;

        var serverDef = context.CreateNew<GameServerDefinition>();
        serverDef.ServerID = 1;
        serverDef.Description = "Admission Test Server";
        serverDef.GameConfiguration = gameConfig;
        serverDef.ServerConfiguration = serverConfig;
        return serverDef;
    }

    private static GameServerEndpoint CreateEndpoint(int port)
    {
        var client = new GameClientDefinition
        {
            Season = 6,
            Episode = 3,
            Language = MUnique.OpenMU.Network.PlugIns.ClientLanguage.English,
        };
        return new GameServerEndpoint
        {
            NetworkPort = port,
            Client = client,
        };
    }

    private static Connection CreatePipeConnection(PipeWriter outputWriter)
    {
        var pipe = new Mock<IDuplexPipe>();
        pipe.SetupGet(p => p.Input).Returns(new Pipe().Reader);
        pipe.SetupGet(p => p.Output).Returns(outputWriter);
        return new Connection(pipe.Object, null, null, NullLogger<Connection>.Instance);
    }

    private static async Task AssertLoginWindowReceivedAsync(
        PipeReader reader,
        CancellationToken cancellationToken)
    {
        var result = await reader.ReadAsync(cancellationToken).ConfigureAwait(false);
        try
        {
            var packet = result.Buffer.ToArray();
            Assert.That(packet.Length, Is.GreaterThanOrEqualTo(GameServerEnteredRef.Length));
            Assert.That(packet[0], Is.EqualTo(GameServerEnteredRef.HeaderType));
            Assert.That(packet[2], Is.EqualTo(GameServerEnteredRef.Code));
            Assert.That(packet[3], Is.EqualTo(GameServerEnteredRef.SubCode));
        }
        finally
        {
            reader.AdvanceTo(result.Buffer.End);
        }
    }

    private static int GetAvailableLoopbackPort()
    {
        using var socket = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
        socket.Bind(new IPEndPoint(IPAddress.Loopback, 0));
        return ((IPEndPoint)socket.LocalEndPoint!).Port;
    }

    private sealed class BlockingFlushPipeWriter(PipeWriter inner) : PipeWriter
    {
        private readonly TaskCompletionSource _flushing = new(TaskCreationOptions.RunContinuationsAsynchronously);
        private readonly TaskCompletionSource<Exception?> _release =
            new(TaskCreationOptions.RunContinuationsAsynchronously);

        public Task Flushing => this._flushing.Task;

        public void Fail(Exception exception) => this._release.TrySetResult(exception);

        public override void Advance(int bytes) => inner.Advance(bytes);

        public override void CancelPendingFlush() => inner.CancelPendingFlush();

        public override void Complete(Exception? exception = null) => inner.Complete(exception);

        public override async ValueTask<FlushResult> FlushAsync(CancellationToken cancellationToken = default)
        {
            this._flushing.TrySetResult();
            var failure = await this._release.Task.WaitAsync(cancellationToken).ConfigureAwait(false);
            if (failure is not null)
            {
                throw failure;
            }

            return await inner.FlushAsync(cancellationToken).ConfigureAwait(false);
        }

        public override Memory<byte> GetMemory(int sizeHint = 0) => inner.GetMemory(sizeHint);

        public override Span<byte> GetSpan(int sizeHint = 0) => inner.GetSpan(sizeHint);
    }

    private sealed class FaultingReceiveConnection(Exception fault) : IConnection
    {
        private readonly Pipe _outputPipe = new();
        private bool _connected = true;

        public event AsyncEventHandler<ReadOnlySequence<byte>>? PacketReceived
        {
            add
            {
            }

            remove
            {
            }
        }

        public event AsyncEventHandler? Disconnected;

        public Guid Id { get; } = Guid.NewGuid();

        public bool Connected => this._connected;

        public EndPoint? EndPoint { get; } = new IPEndPoint(IPAddress.Loopback, 55901);

        public EndPoint? LocalEndPoint { get; } = new IPEndPoint(IPAddress.Loopback, 55901);

        public PipeWriter Output => this._outputPipe.Writer;

        public AsyncLock OutputLock { get; } = new();

        public Task BeginReceiveAsync() => Task.FromException(fault);

        public async ValueTask DisconnectAsync()
        {
            if (!this._connected)
            {
                return;
            }

            this._connected = false;
            await this.Disconnected.SafeInvokeAsync().ConfigureAwait(false);
        }

        public void AddCaptureSink(IPacketCaptureSink sink)
        {
        }

        public void RemoveCaptureSink(IPacketCaptureSink sink)
        {
        }

        public void Dispose()
        {
            this._connected = false;
        }
    }

    private sealed class ErrorCapturingLoggerFactory(TaskCompletionSource<Exception> errorLogged) : ILoggerFactory
    {
        public void AddProvider(ILoggerProvider provider)
        {
        }

        public ILogger CreateLogger(string categoryName) => new ErrorCapturingLogger(errorLogged);

        public void Dispose()
        {
        }

        private sealed class ErrorCapturingLogger(TaskCompletionSource<Exception> errorLogged) : ILogger
        {
            public IDisposable? BeginScope<TState>(TState state)
                where TState : notnull
                => NullScope.Instance;

            public bool IsEnabled(LogLevel logLevel) => true;

            public void Log<TState>(
                LogLevel logLevel,
                EventId eventId,
                TState state,
                Exception? exception,
                Func<TState, Exception?, string> formatter)
            {
                if (logLevel >= LogLevel.Error && exception is not null)
                {
                    errorLogged.TrySetResult(exception);
                }
            }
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
