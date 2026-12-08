// <copyright file="ChatServer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.ChatServer;

using System.Collections.Concurrent;
using System.ComponentModel;
using System.Globalization;
using System.Runtime.CompilerServices;
using System.Security.Cryptography;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Analyzer;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Chat Server Listener that accepts incoming connections.
/// </summary>
public sealed class ChatServer : IChatServer, IDisposable, IConnectionSource
{
    private readonly ChatRoomManager _manager;
    private readonly ILogger<ChatServer> _logger;
    private readonly IIpAddressResolver _addressResolver;
    private readonly ILoggerFactory _loggerFactory;
    private readonly PlugInManager _plugInManager;
    private readonly TimeProvider _timeProvider;
    private readonly RandomNumberGenerator _randomNumberGenerator;
    private readonly ConcurrentDictionary<IChatClient, byte> _connectedClients = new();
    private readonly IList<ChatServerListener> _listeners = new List<ChatServerListener>();
    private readonly object _shutdownSync = new();

    private ITimer? _clientCleanupTimer;
    private ITimer? _roomCleanupTimer;
    private ChatServerSettings? _settings;
    private bool _isDisposed;
    private int _cleaningInactiveClients;
    private int _cleaningUnusedRooms;
    private ServerState _serverState;
    private Task? _shutdownTask;

    /// <summary>
    /// Initializes a new instance of the <see cref="ChatServer" /> class.
    /// </summary>
    /// <param name="addressResolver">The address resolver which returns the address on which the listener will be bound to.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    /// <param name="plugInManager">The plug in manager.</param>
    public ChatServer(IIpAddressResolver addressResolver, ILoggerFactory loggerFactory, PlugInManager plugInManager)
        : this(addressResolver, loggerFactory, plugInManager, TimeProvider.System)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="ChatServer"/> class with a specified clock.
    /// </summary>
    /// <param name="addressResolver">The listener address resolver.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    /// <param name="plugInManager">The plugin manager.</param>
    /// <param name="timeProvider">The clock for registration and cleanup.</param>
    public ChatServer(
        IIpAddressResolver addressResolver,
        ILoggerFactory loggerFactory,
        PlugInManager plugInManager,
        TimeProvider timeProvider)
    {
        this._timeProvider = timeProvider;
        this._addressResolver = addressResolver;
        this._loggerFactory = loggerFactory;
        this._plugInManager = plugInManager;
        this._logger = loggerFactory.CreateLogger<ChatServer>();
        this._manager = new ChatRoomManager(loggerFactory, timeProvider);
        this._randomNumberGenerator = RandomNumberGenerator.Create();
    }

    /// <inheritdoc/>
    public event PropertyChangedEventHandler? PropertyChanged;

    /// <inheritdoc/>
    public string Description => this._settings?.Description ?? string.Empty;

    /// <inheritdoc/>
    public int Id => this.Settings?.ServerId ?? SpecialServerIds.ChatServer;

    /// <inheritdoc />
    public Guid ConfigurationId => this._settings?.Id ?? Guid.Empty;

    /// <inheritdoc />
    public ServerType Type => ServerType.ChatServer;

    /// <inheritdoc/>
    public ServerState ServerState
    {
        get => this._serverState;
        private set
        {
            if (value != this._serverState)
            {
                this._serverState = value;
                this.RaisePropertyChanged();
            }
        }
    }

    /// <inheritdoc/>
    public int MaximumConnections => this.Settings.MaximumConnections;

    /// <inheritdoc/>
    public int CurrentConnections => this._connectedClients.Count;

    private ChatServerSettings Settings => this._settings
        ?? throw new InvalidOperationException("The server was not initialized before");

    /// <inheritdoc />
    public ValueTask<IReadOnlyList<ICapturedConnectionInfo>> GetConnectionsAsync()
    {
        IReadOnlyList<ICapturedConnectionInfo> result = this._connectedClients.Keys
            .OfType<ChatClient>()
            .Select(client => client.Connection is { } connection
                ? new ChatClientConnectionInfo(client, connection, this.Id, this.Description)
                : null)
            .Where(info => info is not null)
            .Select(info => (ICapturedConnectionInfo)info!)
            .ToList();
        return ValueTask.FromResult(result);
    }

    /// <inheritdoc/>
    public async ValueTask<ChatServerAuthenticationInfo?> RegisterClientAsync(ushort roomId, string clientName)
    {
        var room = this._manager.GetChatRoom(roomId);
        if (room is null)
        {
            var errorMessage = $"RegisterClient: Could not find chat room with id {roomId} for '{clientName}'.";
            this._logger.LogError(errorMessage);
            throw new ArgumentException(errorMessage, nameof(roomId));
        }

        var ipAddress = await this._addressResolver.ResolveIPv4Async().ConfigureAwait(false);
        return room.RegisterClient(clientName, ipAddress.ToString(), this.GetRandomAuthenticationToken);
    }

    /// <inheritdoc/>
    public ValueTask<ushort> CreateChatRoomAsync()
    {
        return ValueTask.FromResult(this._manager.CreateChatRoom());
    }

    /// <inheritdoc />
    public async Task StartAsync(CancellationToken cancellationToken)
    {
        await this.StartAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Starts the listener of this chat server instance.
    /// </summary>
    public ValueTask StartAsync()
    {
        if (this.ServerState != ServerState.Stopped)
        {
            return ValueTask.CompletedTask;
        }

        lock (this._shutdownSync)
        {
            this._shutdownTask = null;
        }

        this._logger.LogInformation("Begin starting");
        var oldState = this.ServerState;
        this.ServerState = OpenMU.Interfaces.ServerState.Starting;
        try
        {
            this.CreateListeners();
            foreach (var listener in this._listeners)
            {
                listener.Start();
            }

            this.CreateCleanupTimers();
            this.ServerState = OpenMU.Interfaces.ServerState.Started;
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error while starting");
            this.RemoveCleanupTimers();
            foreach (var listener in this._listeners)
            {
                listener.Stop();
            }

            this._listeners.Clear();
            this.ServerState = oldState;
        }

        this._logger.LogInformation("Finished starting");
        return ValueTask.CompletedTask;
    }

    /// <inheritdoc />
    public Task StopAsync(CancellationToken cancellationToken)
        => this.StartOrJoinShutdownAsync(cancellationToken);

    /// <summary>
    /// Initializes the server with the specified settings.
    /// </summary>
    /// <param name="settings">The settings.</param>
    public void Initialize(ChatServerSettings settings)
    {
        if (this.ServerState != ServerState.Stopped)
        {
            throw new InvalidOperationException("Can only initialize when server is stopped.");
        }

        this._settings = settings;
    }

    /// <inheritdoc/>
    public ValueTask ShutdownAsync()
        => new(this.StartOrJoinShutdownAsync(CancellationToken.None));

    /// <summary>
    /// Performs application-defined tasks associated with freeing, releasing, or resetting unmanaged resources.
    /// </summary>
    public void Dispose()
    {
        if (!this._isDisposed)
        {
            this._isDisposed = true;
            this.RemoveCleanupTimers();
            foreach (var listener in this._listeners)
            {
                listener.Stop();
            }

            this._listeners.Clear();
            this._randomNumberGenerator.Dispose();
        }
    }

    private Task StartOrJoinShutdownAsync(CancellationToken cancellationToken)
    {
        Task shutdownTask;
        lock (this._shutdownSync)
        {
            if (this.ServerState != ServerState.Started && this._shutdownTask is null)
            {
                return Task.CompletedTask;
            }

            shutdownTask = this._shutdownTask ??= this.ShutdownCoreAsync();
        }

        return cancellationToken.CanBeCanceled
            ? shutdownTask.WaitAsync(cancellationToken)
            : shutdownTask;
    }

    private async Task ShutdownCoreAsync()
    {
        this._logger.LogInformation("Begin shutdown");
        this.ServerState = OpenMU.Interfaces.ServerState.Stopping;
        this.RemoveCleanupTimers();
        foreach (var listener in this._listeners)
        {
            listener.Stop();
        }

        this._listeners.Clear();

        this._logger.LogDebug("Disconnecting all clients");
        var clients = this._connectedClients.Keys.ToList();
        var options = new ParallelOptions
        {
            MaxDegreeOfParallelism = Math.Clamp(Environment.ProcessorCount * 4, 16, 64),
        };
        await Parallel.ForEachAsync(
            clients,
            options,
            async (client, _) =>
            {
                try
                {
                    await client.LogOffAsync().ConfigureAwait(false);
                }
                catch (Exception ex)
                {
                    this._logger.LogError(ex, "Error logging client off.");
                }
            }).ConfigureAwait(false);

        this.RaisePropertyChanged(nameof(this.CurrentConnections));
        this.ServerState = OpenMU.Interfaces.ServerState.Stopped;
        this._logger.LogInformation("Finished shutdown");
    }

    private void CreateCleanupTimers()
    {
        this._clientCleanupTimer = this._timeProvider.CreateTimer(
            this.OnClientCleanup,
            null,
            this.Settings.ClientCleanUpInterval,
            this.Settings.ClientCleanUpInterval);
        this._roomCleanupTimer = this._timeProvider.CreateTimer(
            this.OnRoomCleanup,
            null,
            this.Settings.RoomCleanUpInterval,
            this.Settings.RoomCleanUpInterval);
    }

    private void RemoveCleanupTimers()
    {
        Interlocked.Exchange(ref this._clientCleanupTimer, null)?.Dispose();
        Interlocked.Exchange(ref this._roomCleanupTimer, null)?.Dispose();
    }

    private void OnClientCleanup(object? state) => _ = this.CleanupInactiveClientsAsync();

    private void OnRoomCleanup(object? state) => _ = this.CleanupUnusedRoomsAsync();

    private void CreateListeners()
    {
        foreach (var endpoint in this.Settings.Endpoints)
        {
            var listener = new ChatServerListener(endpoint, this._plugInManager, this._loggerFactory);
            listener.ClientAccepted += this.ChatClientAcceptedAsync;
            listener.ClientAccepting += this.ChatClientAcceptingAsync;
            this._listeners.Add(listener);
        }
    }

    private string GetRandomAuthenticationToken(byte clientIndex)
    {
        var authenticationToken = new byte[4];
        this._randomNumberGenerator.GetBytes(authenticationToken, 1, 3);
        authenticationToken[0] = clientIndex;
        var tokenValue = authenticationToken.AsSpan().MakeDwordSmallEndian(0);
        return tokenValue.ToString(CultureInfo.InvariantCulture);
    }

    private ValueTask ChatClientAcceptingAsync(CancelEventArgs e)
    {
        if (this.ServerState != ServerState.Started)
        {
            e.Cancel = true;
            return ValueTask.CompletedTask;
        }

        if (this.Settings.MaximumConnections != int.MaxValue)
        {
            e.Cancel = this.CurrentConnections >= this.Settings.MaximumConnections;
        }

        return ValueTask.CompletedTask;
    }

    private async ValueTask ChatClientAcceptedAsync(ClientAcceptedEventArgs e)
    {
        var chatClient = new ChatClient(
            e.AcceptedConnection,
            this._manager,
            this._loggerFactory.CreateLogger<ChatClient>());
        chatClient.Disconnected += this.ChatClientDisconnected;
        this._connectedClients.TryAdd(chatClient, 0);
        if (this.ServerState != ServerState.Started
            || (this.Settings.MaximumConnections != int.MaxValue
                && this._connectedClients.Count > this.Settings.MaximumConnections))
        {
            await chatClient.LogOffAsync().ConfigureAwait(false);
            return;
        }

        this.RaisePropertyChanged(nameof(this.CurrentConnections));
    }

    private void ChatClientDisconnected(object? sender, EventArgs e)
    {
        if (sender is IChatClient client)
        {
            this._connectedClients.TryRemove(client, out _);
        }

        if (this.ServerState is not (ServerState.Stopping or ServerState.Stopped))
        {
            this.RaisePropertyChanged(nameof(this.CurrentConnections));
        }
    }

    private async Task CleanupInactiveClientsAsync()
    {
        if (this.ServerState != ServerState.Started
            || Interlocked.CompareExchange(ref this._cleaningInactiveClients, 1, 0) != 0)
        {
            return;
        }

        try
        {
            var bottomDateTimeMargin = this._timeProvider.GetUtcNow().UtcDateTime.Subtract(this.Settings.ClientTimeout);

            foreach (var client in this._connectedClients.Keys)
            {
                if (client.LastActivity >= bottomDateTimeMargin)
                {
                    continue;
                }

                this._logger.LogDebug(
                    "Disconnecting client {Client}, because of activity timeout. LastActivity: {ClientLastActivity}",
                    client,
                    client.LastActivity);

                await client.LogOffAsync().ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error during checking for inactive clients");
        }
        finally
        {
            Volatile.Write(ref this._cleaningInactiveClients, 0);
        }
    }

    private async Task CleanupUnusedRoomsAsync()
    {
        if (this.ServerState != ServerState.Started
            || Interlocked.CompareExchange(ref this._cleaningUnusedRooms, 1, 0) != 0)
        {
            return;
        }

        try
        {
            foreach (var room in this._manager.OpenedRooms)
            {
                await room.CloseIfInactiveAsync().ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error during cleanup of unused rooms");
        }
        finally
        {
            Volatile.Write(ref this._cleaningUnusedRooms, 0);
        }
    }

    private void RaisePropertyChanged([CallerMemberName] string? propertyName = null)
    {
        this.PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }
}
