// <copyright file="ConnectionManager.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.Client.Library;

using System;
using System.Collections.Concurrent;
using System.Diagnostics;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.SimpleModulus;
using MUnique.OpenMU.Network.Xor;
using Pipelines.Sockets.Unofficial;

/// <summary>
/// Class which manages the connections which are created through the game client.
/// To identify each connection, we use handles (a simple number).
/// </summary>
public unsafe partial class ConnectionManager
{
    private const int ConnectTimeoutSeconds = 5;

    /// <summary>
    /// Idle time, in seconds, before the OS starts sending TCP keep-alive probes.
    /// </summary>
    private const int KeepAliveIdleSeconds = 4;

    /// <summary>
    /// Interval, in seconds, between TCP keep-alive probes.
    /// </summary>
    private const int KeepAliveIntervalSeconds = 2;

    /// <summary>
    /// Number of unanswered keep-alive probes before the connection is dropped.
    /// </summary>
    private const int KeepAliveRetryCount = 3;

    /// <summary>
    /// The currently active connections, with their handle as key.
    /// </summary>
    private static readonly ConcurrentDictionary<int, ConnectionWrapper> Connections = new();

    // Only handle allocation and publication are serialized. Ordinary sends never take this lock.
    private static readonly object ConnectionsLock = new();

    /// <summary>
    /// The currently used maximum handle number.
    /// </summary>
    private static int _maxHandle;

    /// <summary>
    /// Connects the specified host and port.
    /// </summary>
    /// <param name="hostPtr">The pointer to a string which contains the host (ip or hostname).</param>
    /// <param name="port">The port.</param>
    /// <param name="isEncrypted">
    /// A flag, if the connection is supposed to be encrypted.
    /// This is usually <c>1</c> for connections to the game server, but <c>0</c> for connections to the connect server.
    /// </param>
    /// <param name="onPacketReceived">The native receive callback.
    /// Parameters: handle, size, pointer to the data.</param>
    /// <param name="onDisconnected">The native disconnection callback.
    /// Parameter: handle.</param>
    /// <returns>
    /// The handle of the created connection. If negative, the connection couldn't be established.
    /// </returns>
    [UnmanagedCallersOnly(EntryPoint = "ConnectionManager_Connect")]
    public static int Connect(
        IntPtr hostPtr,
        int port,
        byte isEncrypted,
        delegate* unmanaged<int, int, byte*, void> onPacketReceived,
        delegate* unmanaged<int, void> onDisconnected)
    {
        try
        {
            var host = NativeInterop.PtrToWideString(hostPtr) ?? throw new ArgumentNullException(nameof(hostPtr));
            return ConnectInner(host, port, isEncrypted == 1, onPacketReceived, onDisconnected);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error establishing connection: {ex}");
            return -1;
        }
    }

    /// <summary>
    /// Sends a packet over the connection of the specified handle.
    /// </summary>
    /// <param name="handle">The handle of the connection.</param>
    /// <param name="data">The pointer to the packet data.</param>
    /// <param name="count">The count of bytes which should be sent.</param>
    [UnmanagedCallersOnly(EntryPoint = "ConnectionManager_Send")]
    public static void Send(int handle, byte* data, int count)
    {
        if (!Connections.TryGetValue(handle, out var connection))
        {
            Debug.WriteLine("Connection with handle {0} not found.", handle);
            return;
        }

        try
        {
            if (data is null)
            {
                throw new ArgumentNullException(nameof(data));
            }

            if (count < 2)
            {
                throw new ArgumentOutOfRangeException(nameof(count), count, "Packet header requires two bytes.");
            }

            var bytes = new ReadOnlySpan<byte>(data, count);
            if (count < 3 && (bytes[0] is 0xC2 or 0xC4))
            {
                throw new ArgumentOutOfRangeException(nameof(count), count, "Long packet header must contain 3 bytes.");
            }

            // PROTO-4: C1/C3 frames encode their length in one byte. SetPacketSize
            // would silently write only the low 8 bits, desynchronizing the peer
            // (declared size < actual bytes sent). Fail loudly instead.
            if (count > byte.MaxValue && (bytes[0] is 0xC1 or 0xC3))
            {
                throw new ArgumentException(
                    $"Length {count} exceeds one-byte packet limit {byte.MaxValue}.",
                    nameof(count));
            }

            connection.Send(bytes);
            Debug.WriteLine("Sent {0} bytes with handle {1}", count, handle);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Error sending {count} bytes with handle {handle}: {ex}");
            connection.DisconnectAfterFailure();
        }
    }

    /// <summary>
    /// Begins receiving data for the connection of the specified handle.
    /// </summary>
    /// <param name="connectionHandle">The handle of the connection.</param>
    [UnmanagedCallersOnly(EntryPoint = "ConnectionManager_BeginReceive")]
    public static void BeginReceive(int connectionHandle)
    {
        Connections.TryGetValue(connectionHandle, out var connection);
        connection?.BeginReceive();
    }

    /// <summary>
    /// Disconnects the connection of the specified handle.
    /// </summary>
    /// <param name="connectionHandle">The handle of the connection.</param>
    [UnmanagedCallersOnly(EntryPoint = "ConnectionManager_Disconnect")]
    public static void Disconnect(int connectionHandle)
    {
        DisconnectHandle(connectionHandle);
    }

    private static void DisconnectHandle(int handle)
    {
        // Keep the wrapper reachable until the native callback fence has drained.
        // Otherwise a second caller could return and free its delegate while the first is still waiting.
        if (Connections.TryGetValue(handle, out var connection))
        {
            connection.DisconnectAndDispose();
        }
    }

    private static void CopyBinaryField(byte* source, uint sourceByteLength, Span<byte> destination)
    {
        destination.Clear();
        if (source is null || sourceByteLength == 0 || destination.IsEmpty)
        {
            return;
        }

        var copyLength = (int)Math.Min(sourceByteLength, (uint)destination.Length);
        new ReadOnlySpan<byte>(source, copyLength).CopyTo(destination);
    }

    private static int ConnectInner(
        string host,
        int port,
        bool isEncrypted,
        delegate* unmanaged<int, int, byte*, void> onPacketReceived,
        delegate* unmanaged<int, void> onDisconnected)
    {
        var tcpClient = new TcpClient();
        try
        {
            using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(ConnectTimeoutSeconds));
            ConnectWithDeadline(tcpClient, host, port, deadline.Token);

            // Disable Nagle's algorithm so small gameplay frames do not stall on Delayed ACK timers.
            TrySetSocketOption(tcpClient.Client, SocketOptionName.NoDelay, 1);
            ConfigureKeepAlive(tcpClient.Client);
            var connection = CreateConnection(tcpClient.Client, isEncrypted);
            lock (ConnectionsLock)
            {
                do
                {
                    _maxHandle = _maxHandle == int.MaxValue ? 1 : _maxHandle + 1;
                }
                while (Connections.ContainsKey(_maxHandle));

                var wrapper = new ConnectionWrapper(
                    _maxHandle,
                    connection,
                    onPacketReceived,
                    onDisconnected,
                    tcpClient,
                    RemoveClosedHandle);
                Connections[_maxHandle] = wrapper;
                return _maxHandle;
            }
        }
        catch
        {
            tcpClient.Dispose();
            throw;
        }
    }

    private static void RemoveClosedHandle(int handle, ConnectionWrapper wrapper)
        => Connections.TryRemove(new(handle, wrapper));

    [System.Diagnostics.CodeAnalysis.SuppressMessage(
        "Usage",
        "VSTHRD002",
        Justification = "Synchronous ABI; cancellable socket I/O completes independently of the caller context.")]
    private static void ConnectWithDeadline(TcpClient client, string host, int port, CancellationToken cancellation)
    {
        client.ConnectAsync(host, port, cancellation).AsTask().GetAwaiter().GetResult();
    }

    private static Connection CreateConnection(Socket socket, bool isEncrypted)
    {
        var transport = SocketConnection.Create(socket);
        var encryptor = isEncrypted
            ? new PipelinedXor32Encryptor(new PipelinedSimpleModulusEncryptor(
                transport.Output,
                PipelinedSimpleModulusEncryptor.DefaultClientKey).Writer)
            : null;
        var decryptor = isEncrypted
            ? new PipelinedSimpleModulusDecryptor(transport.Input, PipelinedSimpleModulusDecryptor.DefaultClientKey)
            : null;
        return new Connection(transport, decryptor, encryptor, NullLogger<Connection>.Instance);
    }

    /// <summary>
    /// Enables aggressive TCP keep-alive so the OS detects dead or half-open
    /// connections (server crash, network drop) within ~10 seconds and tears the
    /// socket down. That makes the receive loop fault and raise
    /// <see cref="Connection.Disconnected"/>, which the game client polls to
    /// trigger auto-reconnect. Without this, a peer that vanishes without sending
    /// FIN/RST keeps the connection alive for minutes. Probes are answered by the
    /// healthy peer's OS automatically, so this never drops a live connection.
    /// </summary>
    /// <param name="socket">The connected socket to configure.</param>
    private static void ConfigureKeepAlive(Socket socket)
    {
        try
        {
            socket.SetSocketOption(SocketOptionLevel.Socket, SocketOptionName.KeepAlive, true);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Failed to enable SO_KEEPALIVE: {ex}");
        }

        // Modern cross-platform options (.NET 5+). Set each independently so an
        // unsupported one doesn't skip the others (notably the retry count, which
        // older Windows ignores).
        TrySetSocketOption(socket, SocketOptionName.TcpKeepAliveTime, KeepAliveIdleSeconds);
        TrySetSocketOption(socket, SocketOptionName.TcpKeepAliveInterval, KeepAliveIntervalSeconds);
        TrySetSocketOption(socket, SocketOptionName.TcpKeepAliveRetryCount, KeepAliveRetryCount);

        // Windows fallback/override: SIO_KEEPALIVE_VALS reliably sets the idle
        // time and probe interval (in milliseconds) where the socket options
        // above are sometimes ignored.
        try
        {
            if (OperatingSystem.IsWindows())
            {
                var values = new byte[12];
                BitConverter.GetBytes(1u).CopyTo(values, 0);                                        // on
                BitConverter.GetBytes((uint)(KeepAliveIdleSeconds * 1000)).CopyTo(values, 4);       // idle (ms)
                BitConverter.GetBytes((uint)(KeepAliveIntervalSeconds * 1000)).CopyTo(values, 8);   // interval (ms)
                socket.IOControl(IOControlCode.KeepAliveValues, values, null);
            }
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Failed to configure keep-alive via IOControl: {ex}");
        }
    }

    private static void TrySetSocketOption(Socket socket, SocketOptionName option, int value)
    {
        try
        {
            socket.SetSocketOption(SocketOptionLevel.Tcp, option, value);
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Failed to set socket option {option}: {ex}");
        }
    }
}
