// <copyright file="DefaultTcpGameServerListener.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer;

using System.IO.Pipelines;
using System.Net;
using System.Runtime.CompilerServices;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>
/// A game server listener that listens on a TCP port.
/// To be visible in the server list, this listener also registers the game server at the connect server.
/// </summary>
public class DefaultTcpGameServerListener : IGameServerListener
{
    private static readonly ConditionalWeakTable<IGameServerContext, AsyncLock> ConnectionAcceptLocks = new();

    private readonly ILogger<DefaultTcpGameServerListener> _logger;
    private readonly GameServerEndpoint _endPoint;
    private readonly ServerInfo _gameServerInfo;
    private readonly IGameServerContext _gameContext;
    private readonly IGameServerStateObserver _stateObserver;
    private readonly IIpAddressResolver _addressResolver;
    private readonly ILoggerFactory _loggerFactory;

    private Listener? _listener;
    private bool _isRegistered;
    private volatile bool _isStopping;

    /// <summary>
    /// Initializes a new instance of the <see cref="DefaultTcpGameServerListener" /> class.
    /// </summary>
    /// <param name="endPoint">The endpoint to which this listener is listening.</param>
    /// <param name="gameServerInfo">The game server information.</param>
    /// <param name="gameContext">The game context.</param>
    /// <param name="stateObserver">The connect server.</param>
    /// <param name="addressResolver">The address resolver which returns the address on which the listener will be bound to.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    public DefaultTcpGameServerListener(
        GameServerEndpoint endPoint,
        ServerInfo gameServerInfo,
        IGameServerContext gameContext,
        IGameServerStateObserver stateObserver,
        IIpAddressResolver addressResolver,
        ILoggerFactory loggerFactory)
    {
        this._endPoint = endPoint;
        this._gameServerInfo = gameServerInfo;
        this._gameContext = gameContext;
        this._stateObserver = stateObserver;
        this._addressResolver = addressResolver;
        this._loggerFactory = loggerFactory;
        this._logger = this._loggerFactory.CreateLogger<DefaultTcpGameServerListener>();
    }

    /// <inheritdoc/>
    public event AsyncEventHandler<PlayerConnectedEventArgs>? PlayerConnected;

    private INetworkEncryptionFactoryPlugIn? EncryptionFactoryPlugIn { get; set; }

    private ClientVersion ClientVersion => new(
        this._endPoint.Client!.Season,
        this._endPoint.Client.Episode,
        this._endPoint.Client.Language);

    /// <inheritdoc/>
    public async ValueTask StartAsync()
    {
        if (this._listener is { IsBound: true })
        {
            this._logger.LogDebug("listener is already running.");
            return;
        }

        this._isStopping = false;
        this.EncryptionFactoryPlugIn =
            this._gameContext.PlugInManager.GetStrategy<ClientVersion, INetworkEncryptionFactoryPlugIn>(
                this.ClientVersion)
            ?? this._gameContext.PlugInManager.GetStrategy<ClientVersion, INetworkEncryptionFactoryPlugIn>(default);
        if (this.EncryptionFactoryPlugIn is null)
        {
            this.Log(l => l.LogWarning(
                "No network encryption plugin for version {clientVersion} available. It falls back to default encryption.",
                this.ClientVersion));
        }

        var port = this._endPoint.NetworkPort;
        this._logger.LogInformation("Starting Server Listener, port {port}", port);
        var listener = new Listener(port, this.CreateDecryptor, this.CreateEncryptor, this._loggerFactory);
        listener.ClientAccepted += this.OnClientAcceptedAsync;
        listener.ClientAccepting += this.OnClientAcceptingAsync;
        this._listener = listener;

        var resolverSubscribed = false;
        try
        {
            listener.Start();
            var publishedEndPoint = await this.GetPublishedEndpointAsync(logAlternativePort: true)
                .ConfigureAwait(false);
            this._stateObserver.RegisterGameServer(this._gameServerInfo, publishedEndPoint);
            this._isRegistered = true;

            if (this._addressResolver is ConfigurableIpResolver configurableIpResolver)
            {
                configurableIpResolver.ConfigurationChanged += this.OnResolverConfigurationChanged;
                resolverSubscribed = true;
            }

            this._logger.LogInformation("Server listener started.");
        }
        catch
        {
            if (resolverSubscribed && this._addressResolver is ConfigurableIpResolver configurableIpResolver)
            {
                configurableIpResolver.ConfigurationChanged -= this.OnResolverConfigurationChanged;
            }

            if (this._isRegistered)
            {
                this._isRegistered = false;
                try
                {
                    this._stateObserver.UnregisterGameServer(this._gameServerInfo.Id);
                }
                catch (Exception unregisterEx)
                {
                    this._logger.LogError(
                        unregisterEx,
                        "Failed to roll back game server registration after start failure.");
                }
            }

            listener.ClientAccepted -= this.OnClientAcceptedAsync;
            listener.ClientAccepting -= this.OnClientAcceptingAsync;
            listener.Stop();
            this._listener = null;
            this.EncryptionFactoryPlugIn = null;
            throw;
        }
    }

    /// <inheritdoc/>
    public void Stop()
    {
        this._isStopping = true;
        if (this._addressResolver is ConfigurableIpResolver configurableIpResolver)
        {
            configurableIpResolver.ConfigurationChanged -= this.OnResolverConfigurationChanged;
        }

        var port = this._endPoint.NetworkPort;
        if (this._isRegistered)
        {
            this._isRegistered = false;
            this._stateObserver.UnregisterGameServer(this._gameServerInfo.Id);
        }

        this._logger.LogInformation($"Stopping listener on port {port}.");
        var listener = Interlocked.Exchange(ref this._listener, null);
        if (listener is null || !listener.IsBound)
        {
            this._logger.LogDebug("listener not running, nothing to shut down.");
            return;
        }

        listener.ClientAccepted -= this.OnClientAcceptedAsync;
        listener.ClientAccepting -= this.OnClientAcceptingAsync;
        listener.Stop();

        this._logger.LogInformation($"Stopped listener on port {port}.");
        this.EncryptionFactoryPlugIn = null;
    }

#pragma warning disable VSTHRD100 // Exceptions are handled.
    private async void OnResolverConfigurationChanged(object? sender, EventArgs e)
#pragma warning restore VSTHRD100
    {
        try
        {
            if (this._isStopping || this._listener?.IsBound is not true)
            {
                return;
            }

            var publishedEndPoint = await this.GetPublishedEndpointAsync(logAlternativePort: false)
                .ConfigureAwait(false);
            if (this._isStopping || this._listener?.IsBound is not true)
            {
                return;
            }

            this._stateObserver.RegisterGameServer(this._gameServerInfo, publishedEndPoint);
            this._isRegistered = true;
        }
        catch (Exception ex)
        {
            this._logger.LogError(
                ex,
                "Failed to re-register at game server state observer after the ip resolver has been changed.");
        }
    }

    private async ValueTask<IPEndPoint> GetPublishedEndpointAsync(bool logAlternativePort)
    {
        var port = this._endPoint.NetworkPort;
        if (this._endPoint.AlternativePublishedPort > 0)
        {
            port = this._endPoint.AlternativePublishedPort;
            if (logAlternativePort)
            {
                this._logger.LogWarning(
                    "GameServer endpoint of port {0} has registered an alternative public port of {1}.",
                    this._endPoint.NetworkPort,
                    port);
            }
        }

        var address = await this._addressResolver.ResolveIPv4Async().ConfigureAwait(false);
        return new IPEndPoint(address, port);
    }

    private IPipelinedEncryptor? CreateEncryptor(PipeWriter arg)
    {
        return this.EncryptionFactoryPlugIn is { } plugin
            ? plugin.CreateEncryptor(arg, DataDirection.ServerToClient)
            : new PipelinedEncryptor(arg);
    }

    private IPipelinedDecryptor? CreateDecryptor(PipeReader arg)
    {
        return this.EncryptionFactoryPlugIn is { } plugin
            ? plugin.CreateDecryptor(arg, DataDirection.ClientToServer)
            : new PipelinedDecryptor(arg);
    }

    private ValueTask OnClientAcceptingAsync(ClientAcceptingEventArgs e)
    {
        if (this._isStopping || this._gameContext.PlayerCount >= this._gameContext.ServerConfiguration.MaximumPlayers)
        {
            this.Log(l => l.LogDebug(
                $"The server is full or stopping... disconnecting the game client {e.AcceptingSocket.RemoteEndPoint}"));
            e.Cancel = true;
        }

        return ValueTask.CompletedTask;
    }

    private async ValueTask OnClientAcceptedAsync(ClientAcceptedEventArgs e)
    {
        var connection = e.AcceptedConnection;
        var remoteEndPoint = connection.EndPoint as IPEndPoint;
        if (this._isStopping)
        {
            await connection.DisconnectAsync().ConfigureAwait(false);
            connection.Dispose();
            return;
        }

        this.Log(l => l.LogDebug($"Game Client connected, Address {remoteEndPoint}"));

        var acceptLock = ConnectionAcceptLocks.GetOrCreateValue(this._gameContext);
        using (await acceptLock.LockAsync().ConfigureAwait(false))
        {
            if (this._isStopping
                || this._listener?.IsBound is not true
                || this._gameContext.PlayerCount >= this._gameContext.ServerConfiguration.MaximumPlayers)
            {
                this.Log(l => l.LogDebug(
                    $"Rejecting accepted game client {remoteEndPoint} because the listener stopped or reached capacity."));
                await connection.DisconnectAsync().ConfigureAwait(false);
                connection.Dispose();
                return;
            }

            var remotePlayer = new RemotePlayer(this._gameContext, connection, this.ClientVersion);
            connection.Disconnected += async () =>
            {
                try
                {
                    await remotePlayer.DisconnectAsync().ConfigureAwait(false);
                }
                catch (Exception ex)
                {
                    this._logger.LogError(
                        ex,
                        "Unexpected error while disconnecting remote player {Player}.",
                        remotePlayer);
                }
                finally
                {
                    if (!this._isStopping)
                    {
                        try
                        {
                            this._stateObserver.CurrentConnectionsChanged(
                                this._gameContext.Id,
                                this._gameContext.PlayerCount);
                        }
                        catch (Exception ex)
                        {
                            this._logger.LogError(ex, "Unexpected error while updating current connection count.");
                        }
                    }
                }
            };

            await this.OnPlayerConnectedAsync(remotePlayer).ConfigureAwait(false);
        }

        if (!this._isStopping && connection.Connected)
        {
            _ = Task.Run(connection.BeginReceiveAsync);
        }
    }

    private async ValueTask OnPlayerConnectedAsync(Player player)
    {
        var eventHandler = this.PlayerConnected;
        if (eventHandler != null)
        {
            await eventHandler(new PlayerConnectedEventArgs(player)).ConfigureAwait(false);
        }
        else
        {
            this.Log(l => l.LogError($"Event {nameof(this.PlayerConnected)} was not handled."));
        }

        if (!this._isStopping)
        {
            this._stateObserver.CurrentConnectionsChanged(this._gameContext.Id, this._gameContext.PlayerCount);
        }
    }

    private void Log(Action<ILogger<DefaultTcpGameServerListener>> logAction)
    {
        using var contextScope = this._logger.BeginScope(
            ("GameServer", this._gameContext.Id),
            ("EndPoint", this._endPoint));
        logAction(this._logger);
    }
}
