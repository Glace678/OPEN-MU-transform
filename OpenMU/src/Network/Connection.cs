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
using Nito.AsyncEx.Synchronous;
using Pipelines.Sockets.Unofficial;

/// <summary>
/// A connection which works on <see cref="IDuplexPipe"/>.
/// </summary>
/// <seealso cref="MUnique.OpenMU.Network.PacketPipeReaderBase" />
public sealed class Connection : PacketPipeReaderBase, IConnection
{
    private static readonly ActivitySource ActivitySource = new(typeof(Connection).FullName ?? nameof(Connection));
    private static readonly Meter ConnectionMeter = new(MeterName);
    private static readonly Counter<long> IncomingBytesCounter = ConnectionMeter.CreateCounter<long>("IncomingBytes", "bytes");
    private static readonly Counter<long> OutgoingBytesCounter = ConnectionMeter.CreateCounter<long>("OutgoingBytes", "bytes");
    private static readonly Counter<long> InvalidBlocksCounter = ConnectionMeter.CreateCounter<long>("InvalidBlocks");
    private static readonly Counter<long> ConnectionCounter = ConnectionMeter.CreateCounter<long>("ConnectionCount");

    /// <summary>
    /// The start of an RDP connection attempt.
    /// </summary>
    /// <remarks>
    /// Some hackers try to break into servers.
    /// The packet mostly contains the content "Cookie: mstshash=Administr".
    /// </remarks>
    private static readonly byte[] RdpConnectionAttemptHeader = { 0x03, 0x00, 0x00 };

    private readonly IPipelinedEncryptor? _encryptionPipe;
    private readonly ILogger<Connection> _logger;
    private readonly EndPoint _remoteEndPoint;
    private readonly CancellationTokenSource _disconnectCts = new();
    private readonly CancellationToken _disconnectToken;

    /// <summary>
    /// Lock for the lifecycle of the <see cref="_outgoingCapture"/>. The sinks themselves are
    /// lock-free; this one is just held when a capture is started or stopped, which is a rare
    /// operation and never happens on the path of a data packet.
    /// </summary>
    private readonly object _captureLifecycleLock = new();

    private IDuplexPipe? _duplexPipe;
    private volatile bool _disconnected;
    private int _disconnectSignaled;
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
    public Connection(IDuplexPipe duplexPipe, IPipelinedDecryptor? decryptionPipe, IPipelinedEncryptor? encryptionPipe,
        ILogger<Connection> logger)
    {
        this._duplexPipe = duplexPipe;
        this._encryptionPipe = encryptionPipe;
        this._logger = logger;
        this.Source = decryptionPipe?.Reader ?? this._duplexPipe!.Input;
        this._remoteEndPoint = this.SocketConnection?.Socket.RemoteEndPoint ?? new IPEndPoint(IPAddress.Any, 0);
        this.LocalEndPoint = this.SocketConnection?.Socket.LocalEndPoint;
        this._disconnectToken = this._disconnectCts.Token;
        this.OutputLock = new();
    }

    /// <inheritdoc />
    public event AsyncEventHandler<ReadOnlySequence<byte>>? PacketReceived;

    /// <inheritdoc />
    public event AsyncEventHandler? Disconnected;

    /// <inheritdoc />
    public Guid Id { get; } = Guid.NewGuid();

    /// <inheritdoc />
    public bool Connected => this.SocketConnection != null ? this.SocketConnection.ShutdownKind == PipeShutdownKind.None
        && !this._disconnected : !this._disconnected;

    /// <inheritdoc />
    public EndPoint? EndPoint => this._remoteEndPoint;

    /// <inheritdoc />
    public EndPoint? LocalEndPoint { get; }

    /// <inheritdoc />
    public PipeWriter Output => this.OutputWriter;

    /// <inheritdoc />
    public AsyncLock OutputLock { get; }

    /// <inheritdoc />
    public CancellationToken DisconnectToken => this._disconnectToken;

    /// <summary>
    /// Gets the name of the meter.
    /// </summary>
    internal static string MeterName => typeof(Connection).FullName ?? nameof(Connection);

    /// <summary>
    /// Gets the socket connection, if the <see cref="_duplexPipe"/> is an instance of <see cref="SocketConnection"/>. Otherwise, it returns null.
    /// </summary>
    private SocketConnection? SocketConnection => this._duplexPipe as SocketConnection;

    /// <summary>
    /// Gets the <see cref="ExtendedPipeWriter"/> of the <see cref="Output"/>, which is also
    /// the place where the outgoing data packets are captured.
    /// </summary>
    private ExtendedPipeWriter OutputWriter
    {
        get
        {
            if (this._duplexPipe is not { } duplexPipe)
            {
                return this._outputWriter ?? throw new InvalidOperationException("Connection is already disconnected.");
            }

            return this.GetOrCreateOutputWriter(duplexPipe);
        }
    }

    /// <inheritdoc/>
    public override string ToString() => this._remoteEndPoint?.ToString() ?? $"{base.ToString()} {this.GetHashCode()}";

    /// <inheritdoc/>
    public async Task BeginReceiveAsync()
    {
        try
        {
            ConnectionCounter.Add(1);
            await this.ReadSourceAsync().ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            // not an error which we need to handle.
        }
        catch (Exception ex)
        {
            await this.TryOnCompleteAsync(ex).ConfigureAwait(false);
            return;
        }

        await this.TryOnCompleteAsync(null).ConfigureAwait(false);
    }

    /// <inheritdoc />
    public ValueTask DisconnectAsync()
    {
        return this.DisconnectCoreAsync(null);
    }

    /// <inheritdoc />
    public void AddCaptureSink(IPacketCaptureSink sink)
    {
        ImmutableInterlocked.Update(ref this._captureSinks, static (sinks,
            added) => sinks.Contains(added) ? sinks : sinks.Add(added), sink);
        this.StartCapturingOutgoingData();
    }

    /// <inheritdoc />
    public void RemoveCaptureSink(IPacketCaptureSink sink)
    {
        ImmutableInterlocked.Update(ref this._captureSinks, static (sinks, removed) => sinks.Remove(removed), sink);
        if (this._captureSinks.IsEmpty)
        {
            this.StopCapturing();
        }
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        // Detach the event handlers atomically before triggering the disconnect. A synchronous
        // wait on DisconnectAsync here could deadlock when a Disconnected handler runs on
        // the same synchronization context.
        Interlocked.Exchange(ref this.PacketReceived, null);
        Interlocked.Exchange(ref this.Disconnected, null);
        this.StopCapturing();

        // Fire and forget is required to avoid a sync-context deadlock, but observe failures
        // instead of letting an unobserved exception tear down the process.
        _ = DisconnectAndObserveAsync(this);

        static async Task DisconnectAndObserveAsync(Connection connection)
        {
            try
            {
                await connection.DisconnectAsync().ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                // Disconnect is best-effort; a static logger would risk a circular dependency here.
                System.Diagnostics.Debug.WriteLine("DisconnectAsync during Dispose failed: " + ex);
            }
        }
    }

    /// <inheritdoc />
    protected override async ValueTask OnCompleteAsync(Exception? exception)
    {
        using var scope = this._logger.BeginScope(this._remoteEndPoint);
        if (exception is InvalidBlockChecksumException)
        {
            InvalidBlocksCounter.Add(1, new KeyValuePair<string, object?>("RemoteEndPoint", this._remoteEndPoint));
        }

        if (exception != null)
        {
            if (exception is ConnectionResetException)
            {
                this._logger.LogInformation(exception, "Connection was closed.");
            }
            else if (exception is ConnectionAbortedException)
            {
                this._logger.LogInformation(exception, "Connection was aborted by the server.");
            }
            else if (exception is InvalidOperationException && exception.Message == "Reading is not allowed after reader was completed.")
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

        await this.DisconnectCoreAsync(exception).ConfigureAwait(false);
    }

    /// <summary>
    /// Reads the mu online packet by raising <see cref="PacketReceived" />.
    /// </summary>
    /// <param name="packet">The mu online packet.</param>
    /// <returns><see langword="true" />, if the flush was successful or not required.<see langword="false" />, if the pipe reader is completed and no longer reading data.</returns>
    protected override async ValueTask<bool> ReadPacketAsync(ReadOnlySequence<byte> packet)
    {
        IncomingBytesCounter.Add(packet.Length);

        using var activity = ActivitySource.CreateActivity("Read Packet", ActivityKind.Server);
        if (activity is not null)
        {
            if (activity.IsAllDataRequested)
            {
                activity.SetTag("remoteEndPoint", this._remoteEndPoint);
                activity.SetTag("packetLength", packet.Length);
                if (TryGetPacketHeader(in packet, out var packetHeader))
                {
                    activity.SetTag("packetHeader", packetHeader);
                }
            }

            activity.Start();
        }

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
            return true;
        }
        finally
        {
            activity?.Stop();
        }
    }

    private static bool TryGetPacketHeader(in ReadOnlySequence<byte> packet, out byte header)
    {
        if (packet.FirstSpan.Length > 0)
        {
            header = packet.FirstSpan[0];
            return true;
        }

        if (packet.IsEmpty)
        {
            header = 0;
            return false;
        }

        foreach (var segment in packet)
        {
            if (!segment.IsEmpty)
            {
                header = segment.Span[0];
                return true;
            }
        }

        header = 0;
        return false;
    }

    /// <summary>
    /// Gets the <see cref="ExtendedPipeWriter"/>, or creates it, if it doesn't exist yet.
    /// It's created atomically, so that the capturing is attached to the same instance which
    /// is used by the <see cref="Output"/>.
    /// </summary>
    /// <param name="duplexPipe">The duplex pipe of the connection.</param>
    /// <returns>The <see cref="ExtendedPipeWriter"/> of this connection.</returns>
    private ExtendedPipeWriter GetOrCreateOutputWriter(IDuplexPipe duplexPipe)
    {
        if (this._outputWriter is { } existingWriter)
        {
            return existingWriter;
        }

        var createdWriter = new ExtendedPipeWriter(this._encryptionPipe?.Writer ?? duplexPipe.Output, OutgoingBytesCounter);
        return Interlocked.CompareExchange(ref this._outputWriter, createdWriter, null) ?? createdWriter;
    }

    /// <summary>
    /// Starts to capture the outgoing data packets, if it's not running yet. The incoming
    /// packets don't need that, because they arrive as complete packets anyway.
    /// </summary>
    private void StartCapturingOutgoingData()
    {
        lock (this._captureLifecycleLock)
        {
            if (this._outgoingCapture is not null || this._captureSinks.IsEmpty || this._disconnected
                || this._duplexPipe is not { } duplexPipe)
            {
                return;
            }

            var capture = new CapturedPacketReader(this.OnPacketSent, this.StopCapturing, this._logger);
            this._outgoingCapture = capture;

            // We don't use the OutputWriter property here, because the connection may already
            // be disconnected - in that case there is no outgoing traffic to capture anymore.
            this.GetOrCreateOutputWriter(duplexPipe).PendingCaptureWriter = capture.Writer;
            capture.Start();
        }
    }

    /// <summary>
    /// Stops the capturing of the outgoing data packets, so that nothing is copied anymore
    /// when nobody is watching. The <see cref="ExtendedPipeWriter"/> applies this at the next
    /// packet boundary, so a capture never starts or ends in the middle of a data packet.
    /// </summary>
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

    private async ValueTask DisconnectCoreAsync(Exception? outputCompletionException)
    {
        using var scope = this._logger.BeginScope(this._remoteEndPoint);
        if (Interlocked.Exchange(ref this._disconnectSignaled, 1) == 1)
        {
            this._logger.LogDebug("Connection already disconnected.");
            return;
        }

        this._disconnected = true;
        this.CancelDisconnectToken();
        ConnectionCounter.Add(-1);
        this._logger.LogDebug("Disconnecting...");
        try
        {
            if (this._duplexPipe is { } duplexPipe)
            {
                await this.CompletePipesAndDisposeAsync(duplexPipe, outputCompletionException).ConfigureAwait(false);
            }
        }
        finally
        {
            this._logger.LogDebug("Disconnected");
            this._disconnected = true;

            try
            {
                await this.Disconnected.SafeInvokeAsync().ConfigureAwait(false);
            }
            finally
            {
                this._disconnectCts.Dispose();
            }
        }
    }

    private void CancelDisconnectToken()
    {
        try
        {
            this._disconnectCts.Cancel();
        }
        catch (ObjectDisposedException)
        {
            // Already disposed during teardown.
        }
    }

    private async ValueTask CompletePipesAndDisposeAsync(IDuplexPipe duplexPipe, Exception? outputCompletionException)
    {
        try
        {
            await this.Source.CompleteAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._logger.LogDebug(ex, "Error while completing source pipe during disconnect.");
        }

        var activeOutputWriter = (PipeWriter?)this._outputWriter ?? this._encryptionPipe?.Writer ?? duplexPipe.Output;
        var downstreamOutput = this._encryptionPipe is not null ? duplexPipe.Output : null;
        await this.CompleteOutputWriterAsync(activeOutputWriter, downstreamOutput, outputCompletionException)
            .ConfigureAwait(false);

        try
        {
            (duplexPipe as IDisposable)?.Dispose();
        }
        finally
        {
            this._duplexPipe = null;
        }
    }

    private async ValueTask CompleteOutputWriterAsync(
        PipeWriter outputWriter,
        PipeWriter? downstreamOutput,
        Exception? exception)
    {
        this.TryCancelPendingFlush(outputWriter);
        if (downstreamOutput is not null)
        {
            this.TryCancelPendingFlush(downstreamOutput);
        }

        // Acquire OutputLock only to complete the PipeWriter without racing an active sender,
        // and release it before invoking Disconnected callbacks to prevent reentrancy deadlocks.
        using (await this.OutputLock.LockAsync().ConfigureAwait(false))
        {
            try
            {
                await outputWriter.CompleteAsync(exception).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this._logger.LogDebug(ex, "Error while completing output pipe during disconnect.");
            }
        }
    }

    private void TryCancelPendingFlush(PipeWriter writer)
    {
        try
        {
            writer.CancelPendingFlush();
        }
        catch (Exception ex)
        {
            this._logger.LogDebug(ex, "Error while canceling pending output flush during disconnect.");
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