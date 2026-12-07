// <copyright file="ChatRoom.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.ChatServer;

using System.Collections.Immutable;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Interfaces;

/// <summary>
/// This class represents a Chat Room.
/// </summary>
internal sealed class ChatRoom : IDisposable, IAsyncDisposable
{
    private static readonly TimeSpan RegistrationLifetime = TimeSpan.FromSeconds(30);
    private readonly ILogger<ChatRoom> _logger;
    private readonly TimeProvider _timeProvider;
    private readonly TaskCompletionSource _closed = new(TaskCreationOptions.RunContinuationsAsynchronously);

    /// <summary>
    /// Nicknames of the registered Clients.
    /// </summary>
    private readonly List<RoomRegistration> _registeredClients = new(2);

    private readonly SemaphoreSlim _lock = new(1, 1);
    private long _authenticationDeadlineTicks;

    /// <summary>
    /// Gets the <see cref="IChatClient"/>s which are currently connected to the ChatRoom.
    /// </summary>
    private ImmutableList<IChatClient> _connectedClients = ImmutableList<IChatClient>.Empty;

    private int _lastUsedClientIndex = -1;

    private volatile bool _isClosing;

    /// <summary>
    /// Initializes a new instance of the <see cref="ChatRoom" /> class.
    /// </summary>
    /// <param name="roomId">The room identifier.</param>
    /// <param name="logger">The logger.</param>
    public ChatRoom(ushort roomId, ILogger<ChatRoom> logger)
        : this(roomId, logger, TimeProvider.System)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="ChatRoom"/> class with a specified clock.
    /// </summary>
    /// <param name="roomId">The room identifier.</param>
    /// <param name="logger">The logger.</param>
    /// <param name="timeProvider">The room expiration clock.</param>
    internal ChatRoom(ushort roomId, ILogger<ChatRoom> logger, TimeProvider timeProvider)
    {
        this._logger = logger;
        this._timeProvider = timeProvider;
        this._logger.LogDebug("Creating room {RoomId}", roomId);
        this.RoomId = roomId;
        this._authenticationDeadlineTicks = timeProvider.GetUtcNow().AddSeconds(10).UtcTicks;
    }

    /// <summary>
    /// Gets the currently connected clients.
    /// </summary>
    public IReadOnlyCollection<IChatClient> ConnectedClients => Volatile.Read(ref this._connectedClients);

    /// <summary>
    /// Gets the id of the Chat Room.
    /// </summary>
    public ushort RoomId { get; }

    /// <summary>
    /// Gets a datetime indicating until a authentication is required.
    /// </summary>
    public DateTime AuthenticationRequiredUntil
        => new(Interlocked.Read(ref this._authenticationDeadlineTicks), DateTimeKind.Utc);

    /// <summary>
    /// Gets or sets the room closed event handler.
    /// </summary>
    public EventHandler<ChatRoomClosedEventArgs>? RoomClosed { get; set; }

    /// <summary>
    /// Registers a chat client to the chatroom. this is only called
    /// by the game server which will send id to the participants
    /// over the games connection.
    /// </summary>
    /// <param name="authenticationInfo">Authentication information of the participant.</param>
    public void RegisterClient(ChatServerAuthenticationInfo authenticationInfo)
    {
        if (authenticationInfo.RoomId != this.RoomId)
        {
            throw new ArgumentException("Registration belongs to another chat room.", nameof(authenticationInfo));
        }

        this._lock.Wait();
        try
        {
            this.ThrowIfClosing();
            this.RemoveExpiredRegistrations();
            this.AddRegistration(authenticationInfo);
        }
        finally
        {
            this._lock.Release();
        }
    }

    /// <summary>
    /// Gets the next free index. Production callers reserve it atomically with registration.
    /// </summary>
    /// <returns>The index of the next client.</returns>
    public byte GetNextClientIndex()
    {
        this._lock.Wait();
        try
        {
            this.ThrowIfClosing();
            this.RemoveExpiredRegistrations();
            return this.FindFreeIndex();
        }
        finally
        {
            this._lock.Release();
        }
    }

    /// <summary>
    /// Closes this chat room by disconnecting all clients.
    /// </summary>
    public void Close()
    {
        this.Dispose();
    }

    /// <summary>
    /// Performs application-defined tasks associated with freeing, releasing, or resetting unmanaged resources.
    /// </summary>
    public void Dispose()
    {
        // Sync callers initiate teardown without occupying a worker needed by a connection callback.
        var pending = this.DisposeAsync();
        if (!pending.IsCompletedSuccessfully)
        {
            _ = this.ObserveClosingAsync(pending);
        }
    }

    /// <inheritdoc/>
    [System.Diagnostics.CodeAnalysis.SuppressMessage(
        "Microsoft.Usage",
        "CA2213:DisposableFieldsShouldBeDisposed",
        MessageId = "_lock",
        Justification = "Concurrent disposal callers may still be waiting on the semaphore.")]
    [System.Diagnostics.CodeAnalysis.SuppressMessage(
        "Usage",
        "VSTHRD003:Avoid awaiting foreign Tasks",
        Justification = "A completion signal awaited without holding the room semaphore.")]
    public async ValueTask DisposeAsync()
    {
        ImmutableList<IChatClient>? closingClients = null;
        await this._lock.WaitAsync().ConfigureAwait(false);
        try
        {
            if (!this._isClosing)
            {
                closingClients = this.BeginClosing();
            }
        }
        finally
        {
            this._lock.Release();
        }

        if (closingClients is not null)
        {
            await this.FinishClosingAsync(closingClients).ConfigureAwait(false);
        }

        await this._closed.Task.ConfigureAwait(false);
    }

    /// <summary>
    /// Reserves a free index and registers a client using the same critical section.
    /// </summary>
    /// <param name="clientName">The name of the participant.</param>
    /// <param name="hostAddress">The chat server address.</param>
    /// <param name="createToken">Creates the room token for the reserved index.</param>
    /// <returns>The registration to send to the participant.</returns>
    internal ChatServerAuthenticationInfo RegisterClient(
        string clientName,
        string hostAddress,
        Func<byte, string> createToken)
    {
        this._lock.Wait();
        try
        {
            this.ThrowIfClosing();
            this.RemoveExpiredRegistrations();
            var index = this.FindFreeIndex();
            var registration = new ChatServerAuthenticationInfo(
                index, this.RoomId, clientName, hostAddress, createToken(index));
            this.AddRegistration(registration);
            return registration;
        }
        finally
        {
            this._lock.Release();
        }
    }

    /// <summary>
    /// Closes the room if its deadline has expired and fewer than two participants are connected.
    /// </summary>
    /// <returns>The close operation, if expired.</returns>
    internal async ValueTask CloseIfInactiveAsync()
    {
        ImmutableList<IChatClient>? closingClients = null;
        await this._lock.WaitAsync().ConfigureAwait(false);
        try
        {
            if (!this._isClosing && this._connectedClients.Count < 2
                && this.AuthenticationRequiredUntil <= this._timeProvider.GetUtcNow().UtcDateTime)
            {
                closingClients = this.BeginClosing();
            }
        }
        finally
        {
            this._lock.Release();
        }

        if (closingClients is not null)
        {
            await this.FinishClosingAsync(closingClients).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// The specified client will join the chatroom, if its registered. The Nickname is set to the clients object.
    /// </summary>
    /// <param name="chatClient">The chat client.</param>
    /// <returns>True, if the <paramref name="chatClient"/> provides the correct registered id with it's token.</returns>
    internal async ValueTask<bool> TryJoinAsync(IChatClient chatClient)
    {
        ArgumentNullException.ThrowIfNull(chatClient);
        ImmutableList<IChatClient> before;
        ImmutableList<IChatClient> after;
        await this._lock.WaitAsync().ConfigureAwait(false);
        try
        {
            this.ThrowIfClosing();
            this.RemoveExpiredRegistrations();
            var registration = this._registeredClients.Find(candidate => string.Equals(
                candidate.Info.AuthenticationToken,
                chatClient.AuthenticationToken,
                StringComparison.Ordinal));
            if (registration is null)
            {
                return false;
            }

            chatClient.Nickname = registration.Info.ClientName;
            chatClient.Index = registration.Info.Index;
            this._registeredClients.Remove(registration);
            before = this._connectedClients;
            after = before.Add(chatClient);
            Volatile.Write(ref this._connectedClients, after);
        }
        finally
        {
            this._lock.Release();
        }

        await SendChatRoomClientUpdateAsync(before, chatClient, ChatRoomClientUpdateType.Joined).ConfigureAwait(false);
        await chatClient.SendChatRoomClientListAsync(after).ConfigureAwait(false);
        return true;
    }

    /// <summary>
    /// Removes a connected client and closes the room when no clients or valid registrations remain.
    /// </summary>
    /// <param name="chatClient">The chat client.</param>
    internal async ValueTask LeaveAsync(IChatClient chatClient)
    {
        ImmutableList<IChatClient> remaining;
        ImmutableList<IChatClient>? closingClients = null;
        await this._lock.WaitAsync().ConfigureAwait(false);
        try
        {
            if (this._isClosing || !this._connectedClients.Contains(chatClient))
            {
                return;
            }

            remaining = this._connectedClients.Remove(chatClient);
            Volatile.Write(ref this._connectedClients, remaining);
            this.RemoveExpiredRegistrations();
            if (remaining.IsEmpty && this._registeredClients.Count == 0)
            {
                closingClients = this.BeginClosing();
            }
        }
        finally
        {
            this._lock.Release();
        }

        if (closingClients is not null)
        {
            await this.FinishClosingAsync(closingClients).ConfigureAwait(false);
            return;
        }

        await SendChatRoomClientUpdateAsync(remaining, chatClient, ChatRoomClientUpdateType.Left).ConfigureAwait(false);
    }

    /// <summary>
    /// Sends a Message to all chat clients.
    /// </summary>
    /// <param name="senderId">The sender identifier.</param>
    /// <param name="message">The message.</param>
    internal async ValueTask SendMessageAsync(byte senderId, string message)
    {
        if (this._isClosing)
        {
            return;
        }

        ImmutableList<IChatClient> clients;
        await this._lock.WaitAsync().ConfigureAwait(false);
        try
        {
            if (this._isClosing)
            {
                return;
            }

            clients = this._connectedClients;
        }
        finally
        {
            this._lock.Release();
        }

        foreach (var connectedClient in clients)
        {
            await connectedClient.SendMessageAsync(senderId, message).ConfigureAwait(false);
        }
    }

    private static async ValueTask SendChatRoomClientUpdateAsync(
        ImmutableList<IChatClient> clients,
        IChatClient updatedClient,
        ChatRoomClientUpdateType updateType)
    {
        foreach (var client in clients)
        {
            var name = updatedClient.Nickname ?? string.Empty;
            await client.SendChatRoomClientUpdateAsync(updatedClient.Index, name, updateType).ConfigureAwait(false);
        }
    }

    private void ThrowIfClosing()
    {
        ObjectDisposedException.ThrowIf(this._isClosing, this);
    }

    private void AddRegistration(ChatServerAuthenticationInfo info)
    {
        if (this.IsIndexInUse(info.Index))
        {
            throw new ArgumentException("Chat client index is already registered.", nameof(info));
        }

        // The transport DTO still has its original wall-clock constructor; room authority uses this clock.
        var deadline = this._timeProvider.GetUtcNow().Add(RegistrationLifetime);
        Interlocked.Exchange(ref this._authenticationDeadlineTicks, deadline.UtcTicks);
        this._registeredClients.Add(new(info, deadline));
    }

    private void RemoveExpiredRegistrations()
    {
        var now = this._timeProvider.GetUtcNow();
        this._registeredClients.RemoveAll(registration => registration.Deadline <= now);
    }

    private byte FindFreeIndex()
    {
        for (var attempt = 0; attempt <= byte.MaxValue; attempt++)
        {
            var index = unchecked((byte)(this._lastUsedClientIndex + 1));
            this._lastUsedClientIndex = index;
            if (!this.IsIndexInUse(index))
            {
                return index;
            }
        }

        throw new InvalidOperationException("No chat client index is available in this room.");
    }

    private bool IsIndexInUse(byte index)
        => this._connectedClients.Exists(c => c.Index == index)
            || this._registeredClients.Exists(c => c.Info.Index == index);

    private ImmutableList<IChatClient> BeginClosing()
    {
        this._isClosing = true;
        this._registeredClients.Clear();
        var clients = this._connectedClients;
        Volatile.Write(ref this._connectedClients, ImmutableList<IChatClient>.Empty);
        return clients;
    }

    private async Task ObserveClosingAsync(ValueTask pending)
    {
        try
        {
            await pending.ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._logger.LogWarning(ex, "Could not close chat room {RoomId}.", this.RoomId);
        }
    }

    private async ValueTask FinishClosingAsync(ImmutableList<IChatClient> clients)
    {
        try
        {
            foreach (var client in clients)
            {
                await this.LogOffClientAsync(client).ConfigureAwait(false);
            }

            this.RoomClosed?.Invoke(this, new ChatRoomClosedEventArgs(this));
        }
        finally
        {
            this.RoomClosed = null;
            this._closed.TrySetResult();
        }
    }

    private async ValueTask LogOffClientAsync(IChatClient client)
    {
        try
        {
            await client.LogOffAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._logger.LogWarning(
                ex,
                "Could not log off client {Index} in chat room {RoomId}.",
                client.Index,
                this.RoomId);
        }
    }

    private sealed record RoomRegistration(ChatServerAuthenticationInfo Info, DateTimeOffset Deadline);
}
