// <copyright file="ConnectionWrapper.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.Client.Library;

using System;
using System.Buffers;
using System.Diagnostics;
using System.Diagnostics.CodeAnalysis;
using System.IO;
using System.IO.Pipelines;
using System.Net.Sockets;
using System.Threading;
using System.Threading.Channels;
using System.Threading.Tasks;
using MUnique.OpenMU.Network;

/// <summary>
/// A wrapper for a <see cref="Connection"/>.
/// </summary>
public sealed class ConnectionWrapper : IDisposable
{
    private const int StateOpen = 0;
    private const int StateClosingFailure = 1;
    private const int StateClosed = 2;

    private const int MaxQueuedSendPackets = 512;
    private const int MaxQueuedSendBytes = 256 * 1024;

    private readonly object _callbackGate = new();
    private readonly object _sendBudgetLock = new();
    private readonly Channel<OutboundPacket> _sendChannel;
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

    private int _receiveStarted;
    private int _closed;
    private int _callbackDepth;
    private int _queuedSendBytes;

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
        this._sendChannel = Channel.CreateBounded<OutboundPacket>(new BoundedChannelOptions(MaxQueuedSendPackets)
        {
            SingleReader = true,
            SingleWriter = false,
            FullMode = BoundedChannelFullMode.Wait,
        });

        connection.PacketReceived += this.OnPacketReceivedAsync;
        connection.Disconnected += this.OnDisconnectedAsync;
        _ = Task.Run(this.WriteLoopAsync);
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
        if (Interlocked.Exchange(ref this._receiveStarted, 1) != 0 || Volatile.Read(ref this._closed) != StateOpen)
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
        var previousState = Interlocked.Exchange(ref this._closed, StateClosed);
        if (previousState == StateOpen)
        {
            this.DetachCallbacks();
            this.CompleteSendChannel();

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
        if (Volatile.Read(ref this._closed) != StateOpen)
        {
            return;
        }

        var buffer = ArrayPool<byte>.Shared.Rent(bytes.Length);
        try
        {
            var targetSpan = buffer.AsSpan(0, bytes.Length);
            bytes.CopyTo(targetSpan);
            targetSpan.SetPacketSize();
        }
        catch
        {
            ArrayPool<byte>.Shared.Return(buffer);
            throw;
        }

        this.EnqueueSend(buffer, bytes.Length);
    }

    /// <summary>
    /// Sends the specified bytes.
    /// </summary>
    /// <param name="packetFactory">The factory which creates the packet and returns the length of it.</param>
    public void CreateAndSend(Func<PipeWriter, int> packetFactory)
    {
        ArgumentNullException.ThrowIfNull(packetFactory);
        if (Volatile.Read(ref this._closed) != StateOpen)
        {
            return;
        }

        using var writer = new PooledPacketPipeWriter();
        var length = packetFactory(writer);
        this.SendPreparedFrame(writer, length);
    }

    /// <summary>
    /// Sends a packet created from caller-supplied state without allocating a capturing closure.
    /// </summary>
    /// <typeparam name="TState">The state type forwarded to <paramref name="packetFactory"/>.</typeparam>
    /// <param name="state">The state value forwarded to <paramref name="packetFactory"/>.</param>
    /// <param name="packetFactory">The factory which creates the packet and returns the length of it.</param>
    public void CreateAndSend<TState>(TState state, Func<PipeWriter, TState, int> packetFactory)
    {
        ArgumentNullException.ThrowIfNull(packetFactory);
        if (Volatile.Read(ref this._closed) != StateOpen)
        {
            return;
        }

        using var writer = new PooledPacketPipeWriter();
        var length = packetFactory(writer, state);
        this.SendPreparedFrame(writer, length);
    }

    /// <summary>Reports a transport failure asynchronously without blocking the caller on the callback gate.</summary>
    internal void DisconnectAfterFailure()
    {
        if (Interlocked.CompareExchange(ref this._closed, StateClosingFailure, StateOpen) != StateOpen)
        {
            return;
        }

        this.DetachCallbacks();
        this.CompleteSendChannel();
        this._client?.Dispose();
        _ = Task.Run(this.CompleteFailureDisconnectAsync);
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

    private void SendPreparedFrame(PooledPacketPipeWriter writer, int length)
    {
        ValidateFrame(writer.WrittenBuffer, length);
        var buffer = writer.DetachBuffer();
        if (buffer is null)
        {
            return;
        }

        this.EnqueueSend(buffer, length);
    }

    private void ReleaseHandleIfIdle()
    {
        // Keep the handle until active callbacks and any pending failure disconnect finish.
        if (this._callbackDepth == 0 && Volatile.Read(ref this._closed) == StateClosed)
        {
            this._releaseHandle?.Invoke(this._handle, this);
        }
    }

    private async Task CompleteFailureDisconnectAsync()
    {
        this.NotifyDisconnectedIfPending();
        await this.CloseTransportAsync().ConfigureAwait(false);
    }

    private unsafe void NotifyDisconnectedIfPending()
    {
        lock (this._callbackGate)
        {
            if (Volatile.Read(ref this._closed) == StateClosingFailure)
            {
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
                    this._callbackDepth--;
                }
            }

            Volatile.Write(ref this._closed, StateClosed);
            this.ReleaseHandleIfIdle();
        }
    }

    private void EnqueueSend(byte[] buffer, int length)
    {
        if (!this.TryReserveSendBudget(length))
        {
            ArrayPool<byte>.Shared.Return(buffer);
            return;
        }

        var packet = new OutboundPacket(buffer, length);
        if (this._sendChannel.Writer.TryWrite(packet))
        {
            return;
        }

        if (!this.WriteToChannelBlocking(packet))
        {
            ArrayPool<byte>.Shared.Return(buffer);
            this.ReleaseSendBudget(length);
        }
    }

    private bool TryReserveSendBudget(int length)
    {
        lock (this._sendBudgetLock)
        {
            while (Volatile.Read(ref this._closed) == StateOpen &&
                   this._queuedSendBytes > 0 &&
                   this._queuedSendBytes + length > MaxQueuedSendBytes)
            {
                Monitor.Wait(this._sendBudgetLock);
            }

            if (Volatile.Read(ref this._closed) != StateOpen)
            {
                return false;
            }

            this._queuedSendBytes += length;
            return true;
        }
    }

    private void ReleaseSendBudget(int length)
    {
        lock (this._sendBudgetLock)
        {
            this._queuedSendBytes -= length;
            Monitor.PulseAll(this._sendBudgetLock);
        }
    }

    [SuppressMessage(
        "Usage",
        "VSTHRD002",
        Justification = "Only reached under sustained backpressure when the bounded send channel is full.")]
    private bool WriteToChannelBlocking(OutboundPacket packet)
    {
        var writer = this._sendChannel.Writer;
        while (Volatile.Read(ref this._closed) == StateOpen)
        {
            if (writer.TryWrite(packet))
            {
                return true;
            }

            if (!writer.WaitToWriteAsync().AsTask().GetAwaiter().GetResult())
            {
                return false;
            }
        }

        return false;
    }

    private void CompleteSendChannel()
    {
        this._sendChannel.Writer.TryComplete();
        lock (this._sendBudgetLock)
        {
            Monitor.PulseAll(this._sendBudgetLock);
        }
    }

    private async Task WriteLoopAsync()
    {
        var reader = this._sendChannel.Reader;
        try
        {
            while (await reader.WaitToReadAsync().ConfigureAwait(false))
            {
                while (reader.TryRead(out var packet))
                {
                    await this.ProcessOutboundPacketAsync(packet).ConfigureAwait(false);
                }
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Send loop failed on handle {this._handle}: {ex}");
            this.DisconnectAfterFailure();
        }
        finally
        {
            this.CompleteSendChannel();
            while (reader.TryRead(out var leftover))
            {
                ArrayPool<byte>.Shared.Return(leftover.Buffer);
                this.ReleaseSendBudget(leftover.Length);
            }
        }
    }

    private async ValueTask ProcessOutboundPacketAsync(OutboundPacket packet)
    {
        try
        {
            if (Volatile.Read(ref this._closed) != StateOpen)
            {
                return;
            }

            using (await this._connection.OutputLock.LockAsync().ConfigureAwait(false))
            {
                if (Volatile.Read(ref this._closed) != StateOpen)
                {
                    return;
                }

                var targetSpan = this._connection.Output.GetSpan(packet.Length)[..packet.Length];
                packet.Buffer.AsSpan(0, packet.Length).CopyTo(targetSpan);
                this._connection.Output.Advance(packet.Length);

                var result = await this._connection.Output.FlushAsync().ConfigureAwait(false);
                if (result.IsCanceled || result.IsCompleted)
                {
                    throw new IOException("Transport output is no longer available.");
                }
            }
        }
        finally
        {
            ArrayPool<byte>.Shared.Return(packet.Buffer);
            this.ReleaseSendBudget(packet.Length);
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

    private unsafe ValueTask OnPacketReceivedAsync(ReadOnlySequence<byte> args)
    {
        Span<byte> header = stackalloc byte[3];
        while (args.Length >= 2 && Volatile.Read(ref this._closed) == StateOpen)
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
            if (Volatile.Read(ref this._closed) != StateOpen || this._onPacketReceived == null)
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

    private readonly record struct OutboundPacket(byte[] Buffer, int Length);

    private sealed class PooledPacketPipeWriter : PipeWriter, IDisposable
    {
        private byte[]? _buffer;
        private int _written;
        private int _reservedEnd;

        public ReadOnlySpan<byte> WrittenBuffer =>
            this._buffer is null ? ReadOnlySpan<byte>.Empty : this._buffer.AsSpan(0, this._reservedEnd);

        public byte[]? DetachBuffer()
        {
            var detached = this._buffer;
            this._buffer = null;
            this._written = 0;
            this._reservedEnd = 0;
            return detached;
        }

        public void Dispose()
        {
            if (this._buffer is not null)
            {
                ArrayPool<byte>.Shared.Return(this._buffer);
                this._buffer = null;
                this._written = 0;
                this._reservedEnd = 0;
            }
        }

        public override void Advance(int bytes)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(bytes);
            if (bytes == 0)
            {
                return;
            }

            if (this._buffer is null || bytes > this._buffer.Length - this._written)
            {
                throw new ArgumentOutOfRangeException(
                    nameof(bytes),
                    bytes,
                    "Advance exceeds available buffer capacity.");
            }

            this._written += bytes;
            this._reservedEnd = Math.Max(this._reservedEnd, this._written);
        }

        public override void CancelPendingFlush()
        {
        }

        public override void Complete(Exception? exception = null)
        {
        }

        public override ValueTask<FlushResult> FlushAsync(CancellationToken cancellationToken = default)
            => ValueTask.FromResult(new FlushResult(false, false));

        public override Memory<byte> GetMemory(int sizeHint = 0)
        {
            var buffer = this.EnsureCapacity(sizeHint);
            var memory = buffer.AsMemory(this._written);
            var cleared = ClearSpan(memory.Span, sizeHint);
            this._reservedEnd = Math.Max(this._reservedEnd, this._written + cleared);
            return memory;
        }

        public override Span<byte> GetSpan(int sizeHint = 0)
        {
            var buffer = this.EnsureCapacity(sizeHint);
            var span = buffer.AsSpan(this._written);
            var cleared = ClearSpan(span, sizeHint);
            this._reservedEnd = Math.Max(this._reservedEnd, this._written + cleared);
            return span;
        }

        private static int ClearSpan(Span<byte> span, int sizeHint)
        {
            if (sizeHint > 0)
            {
                span[..sizeHint].Clear();
                return sizeHint;
            }

            span.Clear();
            return span.Length;
        }

        private byte[] EnsureCapacity(int sizeHint)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(sizeHint);
            var required = Math.Max(sizeHint, 1);
            if (this._buffer is null)
            {
                this._buffer = ArrayPool<byte>.Shared.Rent(required);
                return this._buffer;
            }

            if (this._buffer.Length - this._written >= required)
            {
                return this._buffer;
            }

            var grown = ArrayPool<byte>.Shared.Rent(Math.Max(this._buffer.Length * 2, this._written + required));
            this._buffer.AsSpan(0, this._written).CopyTo(grown);
            ArrayPool<byte>.Shared.Return(this._buffer);
            this._buffer = grown;
            return grown;
        }
    }
}
