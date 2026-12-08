// <copyright file="Connection.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network;

using System.Buffers;
using System.Collections.Immutable;
using System.Diagnostics;
using System.Diagnostics.Metrics;
using System.IO.Pipelines;
using System.Net;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Network.SimpleModulus;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;
using Pipelines.Sockets.Unofficial;

/// <summary>
/// A connection which works on <see cref="IDuplexPipe"/>.
/// </summary>
/// <seealso cref="MUnique.OpenMU.Network.PacketPipeReaderBase" />
public sealed class Connection : PacketPipeReaderBase, IConnection
{
    private static readonly ActivitySource ActivitySource = new(typeof(Connection).FullName ?? nameof(Connection));
    private static readonly Meter ConnectionMeter = new(MeterName);
    private static readonly Counter<long> IncomingBytesCounter =
        ConnectionMeter.CreateCounter<long>("IncomingBytes", "bytes");
    private static readonly Counter<long> OutgoingBytesCounter =
        ConnectionMeter.CreateCounter<long>("OutgoingBytes", "bytes");
    private static readonly Counter<long> InvalidBlocksCounter =
        ConnectionMeter.CreateCounter<long>("InvalidBlocks");
    private static readonly Counter<long> ConnectionCounter =
        ConnectionMeter.CreateCounter<long>("ConnectionCount");
    private static readonly AsyncLocal<Connection?> ActiveDisconnectConnection = new();

    /// <summary>
    /// The start of an RDP connection attempt.
    /// </summary>
    private static readonly byte[] RdpConnectionAttemptHeader = { 0x03, 0x00, 0x00 };

    private readonly IPipelinedEncryptor? _encryptionPipe;
    private readonly ILogger<Connection> _logger;
    private readonly EndPoint _remoteEndPoint;
    private readonly object _captureLifecycleLock = new();
    private readonly object _disconnectGate = new();

    private IDuplexPipe? _duplexPipe;
    private bool _disconnected;
    private Task? _pipeCloseTask;
    private Task? _disconnectTask;
    private ExtendedPipeWriter? _outputWriter;
    private ImmutableArray<IPacketCaptureSink> _captureSinks = ImmutableArray<IPacketCaptureSink>.Empty;
    private CapturedPacketReader? _outgoingCapture;

    /// <summary>
    /// Initializes a new instance of the <see cref="Connection" /> class.
    /// </summary>
    /// <param name="duplexPipe">The duplex pipe of the (socket) connection.</param>
    /// <param name="decryptionPipe">The decryption pipe.</param>
    /// <param name="encryptionPipe">The encryption pipe.</param>
    /// <param name="logger">The logger.</param>
    public Connection(
        IDuplexPipe duplexPipe,
        IPipelinedDecryptor? decryptionPipe,
        IPipelinedEncryptor? encryptionPipe,
        ILogger<Connection> logger)
    {
        this._duplexPipe = duplexPipe;
        this._encryptionPipe = encryptionPipe;
        this._logger = logger;
        this.Source = decryptionPipe?.Reader ?? this._duplexPipe!.Input;
        this._remoteEndPoint = this.SocketConnection?.Socket.RemoteEndPoint ?? new IPEndPoint(IPAddress.Any, 0);
        this.LocalEndPoint = this.SocketConnection?.Socket.LocalEndPoint;
    }

    /// <inheritdoc />
    public event AsyncEventHandler<ReadOnlySequence<byte>>? PacketReceived;

    /// <inheritdoc />
    public event AsyncEventHandler? Disconnected;

    /// <inheritdoc />
    public Guid Id { get; } = Guid.NewGuid();

    /// <inheritdoc />
    public bool Connected => !Volatile.Read(ref this._disconnected)
        && (this.SocketConnection is null || this.SocketConnection.ShutdownKind == PipeShutdownKind.None);

    /// <inheritdoc />
    public EndPoint? EndPoint => this._remoteEndPoint;

    /// <inheritdoc />
    public EndPoint? LocalEndPoint { get; }

    /// <inheritdoc />
    public PipeWriter Output => this.OutputWriter;

    /// <inheritdoc />
    public AsyncLock OutputLock { get; } = new();

    /// <summary>
    /// Gets the name of the meter.
    /// </summary>
    internal static string MeterName => typeof(Connection).FullName ?? nameof(Connection);

    /// <summary>
    /// Gets the socket connection, if <see cref="_duplexPipe"/> is a <see cref="SocketConnection"/>.
    /// </summary>
    private SocketConnection? SocketConnection => this._duplexPipe as SocketConnection;

    /// <summary>
    /// Gets the <see cref="ExtendedPipeWriter"/> of the <see cref="Output"/>.
    /// </summary>
    private ExtendedPipeWriter OutputWriter
    {
        get
        {
            if (this._duplexPipe is not { } duplexPipe)
            {
                return this._outputWriter
                    ?? throw new InvalidOperationException("Connection is already disconnected.");
            }

            return this.GetOrCreateOutputWriter(duplexPipe);
        }
    }

    /// <inheritdoc/>
    public override string ToString()
        => this._remoteEndPoint?.ToString() ?? $"{base.ToString()} {this.GetHashCode()}";

    /// <inheritdoc/>
    public async Task BeginReceiveAsync()
    {
        using var scope = this._logger.BeginScope(this._remoteEndPoint);
        ConnectionCounter.Add(1);
        try
        {
            await this.ReadSourceAsync().ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            // Normal cancellation during disconnect.
        }
        catch (Exception ex)
        {
            await this.OnCompleteAsync(ex).ConfigureAwait(false);
            return;
        }

        await this.OnCompleteAsync(null).ConfigureAwait(false);
    }

    /// <inheritdoc />
    public ValueTask DisconnectAsync() => this.StartOrJoinDisconnectAsync(null);

    /// <summary>
    /// Closes the underlying input and output pipes serialized under <see cref="OutputLock"/> without awaiting
    /// <see cref="Disconnected"/> event subscribers, preventing cross-flow task-join cycles during concurrent teardown.
    /// </summary>
    /// <returns>A <see cref="ValueTask"/> that completes once pipe teardown has finished.</returns>
    public ValueTask ClosePipesAsync() => this.StartOrJoinPipeCloseAsync(null);

    /// <inheritdoc />
    public void AddCaptureSink(IPacketCaptureSink sink)
    {
        ImmutableInterlocked.Update(
            ref this._captureSinks,
            static (sinks, added) => sinks.Contains(added) ? sinks : sinks.Add(added),
            sink);
        this.StartCapturingOutgoingData();
    }

    /// <inheritdoc />
    public void RemoveCaptureSink(IPacketCaptureSink sink)
    {
        if (ImmutableInterlocked.Update(ref this._captureSinks, static (sinks, removed) => sinks.Remove(removed), sink)
            .IsEmpty)
        {
            this.StopCapturing();
        }
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        Interlocked.Exchange(ref this.PacketReceived, null);
        lock (this._disconnectGate)
        {
            if (this._disconnectTask is null)
            {
                Interlocked.Exchange(ref this.Disconnected, null);
            }
        }

        this.StopCapturing();
        _ = DisconnectAndObserveAsync(this);
    }

    /// <inheritdoc />
    protected override async ValueTask OnCompleteAsync(Exception? exception)
    {
        using var scope = this._logger.BeginScope(this._remoteEndPoint);
        if (exception is InvalidBlockChecksumException or InvalidPacketHeaderException)
        {
            InvalidBlocksCounter.Add(1, new KeyValuePair<string, object?>("RemoteEndPoint", this._remoteEndPoint));
        }

        this.LogCompletionException(exception);
        await this.StartOrJoinDisconnectAsync(exception).ConfigureAwait(false);
    }

    /// <summary>
    /// Reads the mu online packet by raising <see cref="PacketReceived" />.
    /// </summary>
    /// <param name="packet">The mu online packet.</param>
    /// <returns><see langword="true" />, if reading should continue.</returns>
    protected override async ValueTask<bool> ReadPacketAsync(ReadOnlySequence<byte> packet)
    {
        if (Volatile.Read(ref this._disconnected))
        {
            return false;
        }

        IncomingBytesCounter.Add(packet.Length);

        using var activity = ActivitySource.CreateActivity("Read Packet", ActivityKind.Server);
        activity?.SetTag("remoteEndPoint", this._remoteEndPoint)
            .SetTag("rawPacket", packet)
            .Start();
        try
        {
            if (!this._captureSinks.IsEmpty)
            {
                if (packet.IsSingleSegment)
                {
                    this.RaisePacketCaptured(packet.FirstSpan, false);
                }
                else
                {
                    this.RaisePacketCaptured(packet.ToArray(), false);
                }
            }

            await this.PacketReceived.SafeInvokeAsync(packet).ConfigureAwait(false);
            return !Volatile.Read(ref this._disconnected);
        }
        finally
        {
            activity?.Stop();
        }
    }

    private static async Task DisconnectAndObserveAsync(Connection connection)
    {
        try
        {
            await connection.DisconnectAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            Debug.WriteLine("DisconnectAsync during Dispose failed: " + ex);
        }
    }

    private ValueTask StartOrJoinPipeCloseAsync(Exception? completionException)
    {
        Task pipeCloseTask;
        lock (this._disconnectGate)
        {
            Volatile.Write(ref this._disconnected, true);
            pipeCloseTask = this._pipeCloseTask ??= this.ClosePipesOnceAsync(completionException);
        }

        return pipeCloseTask.IsCompletedSuccessfully ? ValueTask.CompletedTask : new ValueTask(pipeCloseTask);
    }

    private ValueTask StartOrJoinDisconnectAsync(Exception? completionException)
    {
        if (ReferenceEquals(ActiveDisconnectConnection.Value, this))
        {
            return ValueTask.CompletedTask;
        }

        Task disconnectTask;
        lock (this._disconnectGate)
        {
            Volatile.Write(ref this._disconnected, true);
            var pipeCloseTask = this._pipeCloseTask ??= this.ClosePipesOnceAsync(completionException);
            disconnectTask = this._disconnectTask ??= this.DisconnectCoreAsync(pipeCloseTask);
        }

        return disconnectTask.IsCompletedSuccessfully ? ValueTask.CompletedTask : new ValueTask(disconnectTask);
    }

    private async Task ClosePipesOnceAsync(Exception? completionException)
    {
        using var scope = this._logger.BeginScope(this._remoteEndPoint);
        ConnectionCounter.Add(-1);
        this._logger.LogDebug("Disconnecting...");
        await this.ClosePipesSerializedAsync(completionException).ConfigureAwait(false);
    }

    private async Task DisconnectCoreAsync(Task pipeCloseTask)
    {
        var previous = ActiveDisconnectConnection.Value;
        ActiveDisconnectConnection.Value = this;
        try
        {
            await pipeCloseTask.ConfigureAwait(false);
        }
        finally
        {
            Volatile.Write(ref this._disconnected, true);
            this._logger.LogDebug("Disconnected");
            try
            {
                var disconnected = Interlocked.Exchange(ref this.Disconnected, null);
                await disconnected.SafeInvokeAsync().ConfigureAwait(false);
            }
            finally
            {
                ActiveDisconnectConnection.Value = previous;
            }
        }
    }

    private async ValueTask ClosePipesSerializedAsync(Exception? completionException)
    {
        var duplexPipe = this._duplexPipe;
        if (duplexPipe is null)
        {
            return;
        }

        this.CancelPendingIo(duplexPipe);
        try
        {
            await this.Source.CompleteAsync(completionException).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._logger.LogDebug(ex, "Error while completing source pipe during disconnect.");
        }

        using (await this.OutputLock.LockAsync().ConfigureAwait(false))
        {
            try
            {
                var writer = (PipeWriter?)this._outputWriter
                    ?? this._encryptionPipe?.Writer
                    ?? duplexPipe.Output;
                writer.CancelPendingFlush();
                await writer.CompleteAsync(completionException).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this._logger.LogDebug(ex, "Error while completing output pipe during disconnect.");
            }
        }

        try
        {
            (duplexPipe as IDisposable)?.Dispose();
        }
        finally
        {
            this._duplexPipe = null;
        }
    }

    private void CancelPendingIo(IDuplexPipe duplexPipe)
    {
        try
        {
            this.Source.CancelPendingRead();
        }
        catch (Exception ex)
        {
            this._logger.LogDebug(ex, "Error cancelling pending pipe read.");
        }

        try
        {
            this._outputWriter?.CancelPendingFlush();
            (this._encryptionPipe?.Writer ?? duplexPipe.Output).CancelPendingFlush();
        }
        catch (Exception ex)
        {
            this._logger.LogDebug(ex, "Error cancelling pending pipe flush.");
        }
    }

    private void LogCompletionException(Exception? exception)
    {
        if (exception is null)
        {
            return;
        }

        if (exception is ConnectionResetException)
        {
            this._logger.LogInformation(exception, "Connection was closed.");
        }
        else if (exception is ConnectionAbortedException)
        {
            this._logger.LogInformation(exception, "Connection was aborted by the server.");
        }
        else if (exception is InvalidOperationException
            && exception.Message == "Reading is not allowed after reader was completed.")
        {
            this._logger.LogInformation(exception, "Reader was completed.");
        }
        else if (exception is InvalidPacketHeaderException packetHeaderException
            && packetHeaderException.Header.Take(3).SequenceEqual(RdpConnectionAttemptHeader))
        {
            this._logger.LogWarning("Connection will be closed, RDP connection attempt by {endPoint}", this.EndPoint);
        }
        else
        {
            this._logger.LogError(exception, "Connection will be disconnected, because of an exception");
        }
    }

    private ExtendedPipeWriter GetOrCreateOutputWriter(IDuplexPipe duplexPipe)
    {
        if (this._outputWriter is { } existingWriter)
        {
            return existingWriter;
        }

        var createdWriter = new ExtendedPipeWriter(
            this._encryptionPipe?.Writer ?? duplexPipe.Output,
            OutgoingBytesCounter);
        return Interlocked.CompareExchange(ref this._outputWriter, createdWriter, null) ?? createdWriter;
    }

    private void StartCapturingOutgoingData()
    {
        lock (this._captureLifecycleLock)
        {
            if (this._outgoingCapture is not null
                || this._captureSinks.IsEmpty
                || Volatile.Read(ref this._disconnected)
                || this._duplexPipe is not { } duplexPipe)
            {
                return;
            }

            var capture = new CapturedPacketReader(this.OnPacketSent, this.StopCapturing, this._logger);
            this._outgoingCapture = capture;
            this.GetOrCreateOutputWriter(duplexPipe).PendingCaptureWriter = capture.Writer;
            capture.Start();
        }
    }

    private void StopCapturing()
    {
        lock (this._captureLifecycleLock)
        {
            if (this._outgoingCapture is not { } capture)
            {
                return;
            }

            this._outgoingCapture = null;
            if (this._outputWriter is { } outputWriter)
            {
                outputWriter.PendingCaptureWriter = null;
            }

            capture.Stop();
        }
    }

    private void OnPacketSent(ReadOnlySpan<byte> packet)
    {
        this.RaisePacketCaptured(packet, true);
    }

    private void RaisePacketCaptured(ReadOnlySpan<byte> packet, bool sent)
    {
        foreach (var sink in this._captureSinks)
        {
            try
            {
                sink.PacketCaptured(packet, sent);
            }
            catch (Exception ex)
            {
                this._logger.LogWarning(ex, "Error in a packet capture sink of connection {connectionId}.", this.Id);
            }
        }
    }
}
