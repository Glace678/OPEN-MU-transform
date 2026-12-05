// <copyright file="ConnectionWrapper.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.Client.Library;

using System;
using System.Buffers;
using System.Diagnostics;
using System.IO.Pipelines;
using System.Threading;
using System.Threading.Tasks;
using MUnique.OpenMU.Network;
using Nito.AsyncEx.Synchronous;

/// <summary>
/// A wrapper for a <see cref="Connection"/>.
/// </summary>
public sealed class ConnectionWrapper : IDisposable
{
    private int _receiveStarted;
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
    public unsafe ConnectionWrapper(int handle, Connection connection, delegate* unmanaged<int, int, byte*, void> onPacketReceived, delegate* unmanaged<int, void> onDisconnected)
    {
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
        if (Interlocked.Exchange(ref this._receiveStarted, 1) != 0 || Volatile.Read(ref this._disposed) != 0)
        {
            return;
        }

        // we never want it on the main thread, so we do a Task.Run.
        // The receive loop must not be fire-and-forget: if it faults (socket reset,
        // corrupt pipe) the exception would otherwise land in an unobserved task and
        // the connection would stay registered as alive while no more bytes flow.
        _ = Task.Run(async () =>
        {
            try
            {
                await this._connection.BeginReceiveAsync();
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"Receive loop failed on handle {this._handle}: {ex.Message}");
                try
                {
                    await this._connection.DisconnectAsync().ConfigureAwait(false);
                }
                catch (Exception innerEx)
                {
                    Debug.WriteLine($"Disconnect after receive failure also failed: {innerEx.Message}");
                }
            }
        });
    }

    private int _disposed;

    /// <inheritdoc />
    public void Dispose()
    {
        // Guard against double-dispose (DisconnectAndDispose + OnDisconnectedAsync both
        // reach here) and unhook the handlers so a disposed wrapper can no longer fire
        // native callbacks or be re-collected while the native side still holds it.
        if (Interlocked.Exchange(ref this._disposed, 1) != 0)
        {
            return;
        }

        this._connection.PacketReceived -= this.OnPacketReceivedAsync;
        this._connection.Disconnected -= this.OnDisconnectedAsync;
        this._connection.Dispose();
    }

    /// <summary>
    /// Disconnects the connection.
    /// </summary>
    public void DisconnectAndDispose()
    {
        if (Interlocked.Exchange(ref this._disposed, 1) != 0)
        {
            return;
        }

        this._connection.PacketReceived -= this.OnPacketReceivedAsync;
        this._connection.Disconnected -= this.OnDisconnectedAsync;

        _ = Task.Run(async () =>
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
        });
    }

    /// <summary>
    /// Sends the specified bytes.
    /// </summary>
    /// <param name="bytes">The bytes.</param>
    public void Send(ReadOnlySpan<byte> bytes)
    {
        using var l = this._connection.OutputLock.Lock();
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
        using var l = this._connection.OutputLock.Lock();
        var length = packetFactory(this._connection.Output);
        this._connection.Output.Advance(length);
        this.FlushOutput();
    }

    private void FlushOutput()
    {
        var flush = this._connection.Output.FlushAsync();
        if (flush.IsCompletedSuccessfully)
        {
            _ = flush.Result;
        }
        else
        {
            // The synchronous native send contract must preserve ordering/backpressure.
            _ = flush.AsTask().WaitAndUnwrapException();
        }
    }

    private unsafe ValueTask OnPacketReceivedAsync(ReadOnlySequence<byte> args)
    {
        Span<byte> header = stackalloc byte[3];
        while (args.Length >= 2 && Volatile.Read(ref this._disposed) == 0)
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
        fixed (byte* pointer = packet)
        {
            this._onPacketReceived(this._handle, packet.Length, pointer);
        }
    }

    private unsafe ValueTask OnDisconnectedAsync()
    {
        if (Volatile.Read(ref this._disposed) != 0)
        {
            return ValueTask.CompletedTask;
        }

        try
        {
            this._onDisconnected(this._handle);
        }
        catch (Exception ex)
        {
            Debug.WriteLine(ex);
        }
        finally
        {
            this.Dispose();
        }

        return ValueTask.CompletedTask;
    }
}