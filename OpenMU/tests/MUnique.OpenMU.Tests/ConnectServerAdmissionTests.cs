// <copyright file="ConnectServerAdmissionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.IO;
using System.IO.Pipelines;
using System.Net;
using System.Net.Sockets;
using System.Threading;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.ConnectServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ConnectServer;
using ConnectServerHost = MUnique.OpenMU.ConnectServer.ConnectServer;

/// <summary>Checks address slot ownership through the real ConnectServer admission and cleanup paths.</summary>
[TestFixture]
[NonParallelizable]
public class ConnectServerAdmissionTests
{
    private static readonly TimeSpan TestTimeout = TimeSpan.FromSeconds(15);

    /// <summary>Transport and client construction errors leave capacity for the next ordinary connection.</summary>
    /// <param name="component">The component whose logger cannot be constructed once.</param>
    [TestCase(typeof(Connection))]
    [TestCase(typeof(Client))]
    public async Task FailedInitializationLeavesTheAddressSlotAvailableAsync(Type component)
    {
        using var timeout = new CancellationTokenSource(TestTimeout);
        var port = GetAvailableLoopbackPort();
        var failOnce = 1;
        var loggerFactory = new Mock<ILoggerFactory>();
        loggerFactory.Setup(f => f.CreateLogger(It.IsAny<string>()))
            .Returns((string category) =>
            {
                if (category == component.FullName && Interlocked.Exchange(ref failOnce, 0) == 1)
                {
                    throw new InvalidOperationException("Injected logger initialization failure.");
                }

                return NullLogger.Instance;
            });
        var server = new ConnectServerHost(CreateSettings(port), loggerFactory.Object);
        var bindSetting = ListenerAddressResolver.EnvironmentVariableName;
        var originalBindAddress = Environment.GetEnvironmentVariable(bindSetting);
        Environment.SetEnvironmentVariable(bindSetting, IPAddress.Loopback.ToString());
        try
        {
            await server.StartAsync().ConfigureAwait(false);
            Assert.That(server.ServerState, Is.EqualTo(ServerState.Started));
            await ExpectPeerClosedAsync(port, timeout.Token).ConfigureAwait(false);
            Assert.That(Volatile.Read(ref failOnce), Is.Zero);
            Assert.That(server.CurrentConnections, Is.Zero);

            using var client = await ConnectAsync(port, timeout.Token).ConfigureAwait(false);
            await ReadHelloAsync(client, timeout.Token).ConfigureAwait(false);
            Assert.That(server.CurrentConnections, Is.EqualTo(1));
            await ExpectPeerClosedAsync(port, timeout.Token).ConfigureAwait(false);

            var accepted = server.ClientListener.GetClientsSnapshot().Single().Connection;
            await accepted.DisconnectAsync().ConfigureAwait(false);
            Assert.That(server.CurrentConnections, Is.Zero);
            using var next = await ConnectAsync(port, timeout.Token).ConfigureAwait(false);
            await ReadHelloAsync(next, timeout.Token).ConfigureAwait(false);
        }
        finally
        {
            Environment.SetEnvironmentVariable(bindSetting, originalBindAddress);
            await server.ShutdownAsync().ConfigureAwait(false);
        }
    }

    /// <summary>Failed asynchronous initialization and a normal close share ownership of the same slot.</summary>
    /// <param name="disconnectBeforeFault">Whether a close completes while the hello flush is suspended.</param>
    [TestCase(false)]
    [TestCase(true)]
    public async Task HelloFailureAndCloseCannotReleaseAReplacementSlotAsync(bool disconnectBeforeFault)
    {
        using var timeout = new CancellationTokenSource(TestTimeout);
        var server = new ConnectServerHost(CreateSettings(0), NullLoggerFactory.Instance);
        var listener = server.ClientListener;
        var output = new DeferredFlushFailure(new Pipe().Writer);
        var pipe = new Mock<IDuplexPipe>();
        pipe.SetupGet(p => p.Input).Returns(new Pipe().Reader);
        pipe.SetupGet(p => p.Output).Returns(output);
        using var first = new Connection(pipe.Object, null, null, NullLogger<Connection>.Instance);
        using var replacement = new Connection(new DuplexPipe(), null, null, NullLogger<Connection>.Instance);
        using var rejected = new Connection(new DuplexPipe(), null, null, NullLogger<Connection>.Instance);

        try
        {
            var initialization = listener.OnClientAcceptedAsync(new ClientAcceptedEventArgs(first)).AsTask();
            await output.Flushing.WaitAsync(timeout.Token).ConfigureAwait(false);
            Assert.That(server.CurrentConnections, Is.EqualTo(1));
            if (disconnectBeforeFault)
            {
                await first.DisconnectAsync().ConfigureAwait(false);
                Assert.That(server.CurrentConnections, Is.Zero);
                await listener.OnClientAcceptedAsync(new ClientAcceptedEventArgs(replacement)).ConfigureAwait(false);
            }

            output.AllowFailure();
            if (disconnectBeforeFault)
            {
                // Disconnect cancels the suspended hello flush via DisconnectToken so SendHelloAsync exits cleanly.
                await initialization.WaitAsync(timeout.Token).ConfigureAwait(false);
            }
            else
            {
                var error = Assert.ThrowsAsync<IOException>(() => initialization.WaitAsync(timeout.Token));
                Assert.That(error!.Message, Is.EqualTo("Injected hello flush failure."));
                Assert.That(server.CurrentConnections, Is.Zero);
                await listener.OnClientAcceptedAsync(new ClientAcceptedEventArgs(replacement)).ConfigureAwait(false);
            }

            await listener.OnClientAcceptedAsync(new ClientAcceptedEventArgs(rejected)).ConfigureAwait(false);
            Assert.That(rejected.Connected, Is.False, "The unregistered transport must be closed.");
            Assert.That(listener.GetClientsSnapshot().Single().Connection, Is.SameAs(replacement));

            await replacement.DisconnectAsync().ConfigureAwait(false);
            Assert.That(server.CurrentConnections, Is.Zero);
        }
        finally
        {
            output.AllowFailure();
            await server.ShutdownAsync().ConfigureAwait(false);
        }
    }

    private static IConnectServerSettings CreateSettings(int port)
    {
        var version = new Mock<IGameClientVersion>();
        version.SetupGet(v => v.Season).Returns(6);
        var settings = new Mock<IConnectServerSettings>();
        settings.SetupGet(s => s.Client).Returns(version.Object);
        settings.SetupGet(s => s.ClientListenerPort).Returns(port);
        settings.SetupGet(s => s.ListenerBacklog).Returns(8);
        settings.SetupGet(s => s.MaxConnections).Returns(8);
        settings.SetupGet(s => s.CheckMaxConnectionsPerAddress).Returns(true);
        settings.SetupGet(s => s.MaxConnectionsPerAddress).Returns(1);
        settings.SetupGet(s => s.MaximumReceiveSize).Returns(64);
        settings.SetupGet(s => s.Timeout).Returns(TimeSpan.FromMinutes(1));
        return settings.Object;
    }

    private static int GetAvailableLoopbackPort()
    {
        using var socket = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
        socket.Bind(new IPEndPoint(IPAddress.Loopback, 0));
        return ((IPEndPoint)socket.LocalEndPoint!).Port;
    }

    private static async Task<TcpClient> ConnectAsync(int port, CancellationToken cancellationToken)
    {
        var client = new TcpClient(AddressFamily.InterNetwork);
        try
        {
            await client.ConnectAsync(IPAddress.Loopback, port, cancellationToken).ConfigureAwait(false);
            return client;
        }
        catch
        {
            client.Dispose();
            throw;
        }
    }

    private static async Task ExpectPeerClosedAsync(int port, CancellationToken cancellationToken)
    {
        using var client = await ConnectAsync(port, cancellationToken).ConfigureAwait(false);
        Assert.That(await client.GetStream().ReadAsync(new byte[1], cancellationToken).ConfigureAwait(false), Is.Zero);
    }

    private static async Task ReadHelloAsync(TcpClient client, CancellationToken cancellationToken)
    {
        var hello = new byte[Hello.Length];
        await client.GetStream().ReadExactlyAsync(hello, cancellationToken).ConfigureAwait(false);
        Assert.That(hello, Is.EqualTo(new byte[] { Hello.HeaderType, (byte)Hello.Length, Hello.Code, Hello.SubCode }));
    }

    private sealed class DeferredFlushFailure(PipeWriter writer) : PipeWriter
    {
        private readonly TaskCompletionSource _flushing = new(TaskCreationOptions.RunContinuationsAsynchronously);
        private readonly TaskCompletionSource _failure = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public Task Flushing => this._flushing.Task;

        public void AllowFailure() => this._failure.TrySetResult();

        public override void Advance(int bytes) => writer.Advance(bytes);

        public override void CancelPendingFlush() => writer.CancelPendingFlush();

        public override void Complete(Exception? exception = null) => writer.Complete(exception);

        public override async ValueTask<FlushResult> FlushAsync(CancellationToken cancellationToken = default)
        {
            this._flushing.TrySetResult();
            await this._failure.Task.WaitAsync(cancellationToken).ConfigureAwait(false);
            throw new IOException("Injected hello flush failure.");
        }

        public override Memory<byte> GetMemory(int sizeHint = 0) => writer.GetMemory(sizeHint);

        public override Span<byte> GetSpan(int sizeHint = 0) => writer.GetSpan(sizeHint);
    }
}
