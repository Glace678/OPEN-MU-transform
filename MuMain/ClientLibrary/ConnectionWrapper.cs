// <copyright file="ConnectionWrapper.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.Client.Library;

using System;
using System.Buffers;
using System.Diagnostics;
using System.IO;
using System.IO.Pipelines;
using System.Net.Sockets;
using System.Threading;
using System.Threading.Tasks;
using MUnique.OpenMU.Network;

/// <summary>
/// A wrapper for a <see cref="Connection"/>.
/// </summary>
public sealed class ConnectionWrapper : IDisposable
{
    private readonly object _callbackGate = new();
    private readonly TcpClient? _client;
    private readonly Action<int, ConnectionWrapper>? _releaseHandle;
    private readonly int _handle;
    private readonly Connection _connection;

    /// <summary>
    /// The unmanaged callback to a packet handler. Parameters:
    ///   - handle
    ///   - packet size
    ///   - pointer to packet.
    /// </summary>
    private readonly unsafe delegate* unmanaged<int, int, byte*, void> _onPacketReceived;

    /// <summary>
    /// The unmanaged callback to a disconnect handler. Parameter: handle.
    /// </summary>
    private readonly unsafe delegate* unmanaged<int, void> _onDisconnected;

    private InspectingPipeWriter? _outputInspector;
    private int _receiveStarted;
    private int _closed;
    private int _callbackDepth;

    /// <summary>
    /// Initializes a new instance of the <see cref="ConnectionWrapper"/> class.
    /// </summary>
    /// <param name="handle">The handle of the connection.</param>
    /// <param name="connection">The connection.</param>
    /// <param name="onPacketReceived">
    /// The pointer to an unmanaged method which is called when a new packet got received.
    /// Parameters: handle, size, pointer to the data.
    /// </param>
    /// <param name="onDisconnected">
    /// The pointer to an unmanaged method which is called when the connection got disconnected.
    /// Parameter: handle.
    /// </param>
    public unsafe ConnectionWrapper(
        int handle,
        Connection connection,
        delegate* unmanaged<int, int, byte*, void> onPacketReceived,
        delegate* unmanaged<int, void> onDisconnected)
        : this(handle, connection, onPacketReceived, onDisconnected, null, null)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="ConnectionWrapper"/> class with socket ownership.
    /// </summary>
    /// <param name="handle">The native connection handle.</param>
    /// <param name="connection">The framed transport.</param>
    /// <param name="onPacketReceived">The native packet callback.</param>
    /// <param name="onDisconnected">The native disconnect callback.</param>
    /// <param name="client">The owned socket, if any.</param>
    /// <param name="releaseHandle">The exact-entry removal callback.</param>
    internal unsafe ConnectionWrapper(
        int handle,
        Connection connection,
        delegate* unmanaged<int, int, byte*, void> onPacketReceived,
        delegate* unmanaged<int, void> onDisconnected,
        TcpClient? client,
        Action<int, ConnectionWrapper>? releaseHandle)
    {
        this._client = client;
        this._releaseHandle = releaseHandle;
        this._handle = handle;
        this._connection = connection;
        this._onPacketReceived = onPacketReceived;
        this._onDisconnected = onDisconnected;

        connection.PacketReceived += this.OnPacketReceivedAsync;
        connection.Disconnected += this.OnDisconnectedAsync;
    }

    /// <summary>
    /// Gets the output pipe writer.
    /// </summary>
    internal PipeWriter Output => this._connection.Output;

    /// <summary>
    /// Begins receiving packets from the client.
    /// </summary>
    public void BeginReceive()
    {
        if (Interlocked.Exchange(ref this._receiveStarted, 1) != 0 || Volatile.Read(ref this._closed) != 0)
        {
            return;
        }

        _ = Task.Run(this.ReceiveAsync);
    }

    /// <inheritdoc />
    public void Dispose() => this.DisconnectAndDispose();

    /// <summary>Revokes native callback access synchronously, then tears down the transport.</summary>
    public void DisconnectAndDispose()
    {
        if (Interlocked.Exchange(ref this._closed, 1) == 0)
        {
            this.DetachCallbacks();

            // Interrupt socket backpressure before waiting for a callback that may itself be sending.
            this._client?.Dispose();
            _ = Task.Run(this.CloseTransportAsync);
        }

        lock (this._callbackGate)
        {
            this.ReleaseHandleIfIdle();
        }
    }

    /// <summary>
    /// Sends the specified bytes.
    /// </summary>
    /// <param name="bytes">The bytes.</param>
    public void Send(ReadOnlySpan<byte> bytes)
    {
        using var l = this._connection.OutputLock.Lock();
        if (Volatile.Read(ref this._closed) != 0)
        {
            return;
        }

        var targetSpan = this._connection.Output.GetSpan(bytes.Length)[..bytes.Length];

        bytes.CopyTo(targetSpan);
        targetSpan.SetPacketSize();
        this._connection.Output.Advance(bytes.Length);
        this.FlushOutput();
    }

    /// <summary>
    /// Sends the specified bytes.
    /// </summary>
    /// <param name="packetFactory">The factory which creates the packet and returns the length of it.</param>
    public void CreateAndSend(Func<PipeWriter, int> packetFactory)
    {
        ArgumentNullException.ThrowIfNull(packetFactory);

        using var l = this._connection.OutputLock.Lock();
        if (Volatile.Read(ref this._closed) != 0)
        {
            return;
        }

        var inspector = this._outputInspector ??= new InspectingPipeWriter(this._connection.Output);
        inspector.Reset();
        try
        {
            var length = packetFactory(inspector);
            ValidateFrame(inspector.LastMemory.Span, length);
            this._connection.Output.Advance(length);
            this.FlushOutput();
        }
        finally
        {
            inspector.Reset();
        }
    }

    /// <summary>Reports a transport failure exactly once before releasing native callback ownership.</summary>
    internal unsafe void DisconnectAfterFailure()
    {
        lock (this._callbackGate)
        {
            if (Interlocked.Exchange(ref this._closed, 1) != 0)
            {
                return;
            }

            this._callbackDepth++;
            try
            {
                if (this._onDisconnected != null)
                {
                    this._onDisconnected(this._handle);
                }
            }
            finally
            {
                this.DetachCallbacks();
                this._client?.Dispose();
                this._connection.Dispose();
                this._callbackDepth--;
                this.ReleaseHandleIfIdle();
            }
        }
    }

    private static void ValidateFrame(ReadOnlySpan<byte> buffer, int length)
    {
        if (length < 2)
        {
            throw new ArgumentOutOfRangeException(nameof(length), length, "Packet header requires at least 2 bytes.");
        }

        if (length > buffer.Length)
        {
            throw new ArgumentOutOfRangeException(
                nameof(length),
                length,
                $"Packet length {length} exceeds written buffer capacity {buffer.Length}.");
        }

        var headerType = buffer[0];
        if (headerType is 0xC1 or 0xC3)
        {
            // PROTO-4: C1/C3 frames encode length in one byte; larger frames clamp to 255 and desync framing.
            if (length > byte.MaxValue)
            {
                throw new ArgumentException(
                    $"Length {length} exceeds one-byte packet limit {byte.MaxValue}.",
                    nameof(length));
            }

            var encodedLength = buffer[1];
            if (encodedLength != length)
            {
                throw new ArgumentException(
                    $"Encoded header length {encodedLength} does not match frame length {length}.",
                    nameof(length));
            }

            return;
        }

        if (headerType is 0xC2 or 0xC4)
        {
            if (length < 3)
            {
                throw new ArgumentOutOfRangeException(
                    nameof(length),
                    length,
                    "Long packet header requires at least 3 bytes.");
            }

            if (length > ushort.MaxValue)
            {
                throw new ArgumentException(
                    $"Length {length} exceeds two-byte packet limit {ushort.MaxValue}.",
                    nameof(length));
            }

            var encodedLength = (buffer[1] << 8) | buffer[2];
            if (encodedLength != length)
            {
                throw new ArgumentException(
                    $"Encoded header length {encodedLength} does not match frame length {length}.",
                    nameof(length));
            }

            return;
        }

        throw new ArgumentException($"Unsupported packet header type 0x{headerType:X2}.", nameof(length));
    }

    private void ReleaseHandleIfIdle()
    {
        // A native callback may Disconnect itself. Keep the handle until that outer invocation returns.
        if (this._callbackDepth == 0 && Volatile.Read(ref this._closed) != 0)
        {
            this._releaseHandle?.Invoke(this._handle, this);
        }
    }

    private async Task ReceiveAsync()
    {
        try
        {
            await this._connection.BeginReceiveAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Receive failed on handle {this._handle}: {ex}");
        }
        finally
        {
            await this.OnDisconnectedAsync().ConfigureAwait(false);
        }
    }

    private async Task CloseTransportAsync()
    {
        try
        {
            await this._connection.DisconnectAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            Debug.WriteLine(ex);
        }
        finally
        {
            this._connection.Dispose();
        }
    }

    private void DetachCallbacks()
    {
        this._connection.PacketReceived -= this.OnPacketReceivedAsync;
        this._connection.Disconnected -= this.OnDisconnectedAsync;
    }

    [System.Diagnostics.CodeAnalysis.SuppressMessage(
        "Usage",
        "VSTHRD002",
        Justification = "Native sends return only after ordered flush. The socket consumer runs independently.")]
    private void FlushOutput()
    {
        var flush = this._connection.Output.FlushAsync();

        // Avoid allocating a Task on the normal, synchronous socket-pipe fast path.
        var result = flush.IsCompletedSuccessfully
            ? flush.GetAwaiter().GetResult()
            : flush.AsTask().GetAwaiter().GetResult();
        if (result.IsCanceled || result.IsCompleted)
        {
            throw new IOException("Transport output is no longer available.");
        }
    }

    private unsafe ValueTask OnPacketReceivedAsync(ReadOnlySequence<byte> args)
    {
        Span<byte> header = stackalloc byte[3];
        while (args.Length >= 2 && Volatile.Read(ref this._closed) == 0)
        {
            // The pipeline owns this memory through the synchronous native callback.
            // A split header or payload is legal, including an empty first segment.
            var first = args.FirstSpan;
            int available = (int)Math.Min(3L, args.Length);
            scoped ReadOnlySpan<byte> prefix = first;
            if (first.Length < available)
            {
                args.Slice(0, available).CopyTo(header);
                prefix = header[..available];
            }

            int need = prefix[0] is 0xC2 or 0xC4 ? 3 : 2;
            if (prefix.Length < need || prefix[0] is not (0xC1 or 0xC2 or 0xC3 or 0xC4))
            {
                break;
            }

            int size = need == 2 ? prefix[1] : (prefix[1] << 8) | prefix[2];
            if (size < need || size > args.Length)
            {
                break;
            }

            if (first.Length >= size)
            {
                this.Dispatch(first[..size]);
            }
            else
            {
                var rented = ArrayPool<byte>.Shared.Rent(size);
                try
                {
                    var frame = rented.AsSpan(0, size);
                    args.Slice(0, size).CopyTo(frame);
                    this.Dispatch(frame);
                }
                finally
                {
                    ArrayPool<byte>.Shared.Return(rented);
                }
            }

            args = args.Slice(size);
        }

        return ValueTask.CompletedTask;
    }

    private unsafe void Dispatch(ReadOnlySpan<byte> packet)
    {
        lock (this._callbackGate)
        {
            if (Volatile.Read(ref this._closed) != 0 || this._onPacketReceived == null)
            {
                return;
            }

            this._callbackDepth++;
            try
            {
                fixed (byte* pointer = packet)
                {
                    this._onPacketReceived(this._handle, packet.Length, pointer);
                }
            }
            finally
            {
                this._callbackDepth--;
                this.ReleaseHandleIfIdle();
            }
        }
    }

    private ValueTask OnDisconnectedAsync()
    {
        this.DisconnectAfterFailure();
        return ValueTask.CompletedTask;
    }

    private sealed class InspectingPipeWriter : PipeWriter
    {
        private readonly PipeWriter _target;
        private Memory<byte> _lastMemory;

        public InspectingPipeWriter(PipeWriter target) => this._target = target;

        public ReadOnlyMemory<byte> LastMemory => this._lastMemory;

        public void Reset() => this._lastMemory = default;

        public override void Advance(int bytes) => this._target.Advance(bytes);

        public override void CancelPendingFlush() => this._target.CancelPendingFlush();

        public override void Complete(Exception? exception = null) => this._target.Complete(exception);

        public override ValueTask<FlushResult> FlushAsync(CancellationToken cancellationToken = default)
            => this._target.FlushAsync(cancellationToken);

        public override Memory<byte> GetMemory(int sizeHint = 0)
        {
            var memory = this._target.GetMemory(sizeHint);
            this._lastMemory = memory;
            return memory;
        }

        public override Span<byte> GetSpan(int sizeHint = 0)
        {
            // Match ExtendedPipeWriter.GetSpan zero-initialization while retaining a view for validation.
            var memory = this._target.GetMemory(sizeHint);
            memory.Span.Clear();
            this._lastMemory = memory;
            return memory.Span;
        }
    }
}
