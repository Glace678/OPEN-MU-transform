// <copyright file="ClientListener.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Admit and track clients after transport construction.
// Entry: Listener's socket preflight and accepted-connection callback.
// Collaborators: Client, address counting, and connect-server packet handler.
// Invariant: An address slot is owned by exactly one registered client.
namespace MUnique.OpenMU.ConnectServer;

using System.Net;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.ConnectServer.PacketHandler;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;

/// <summary>
/// The listener which is waiting for new connecting clients.
/// </summary>
internal class ClientListener
{
    private readonly ILoggerFactory _loggerFactory;
    private readonly ILogger<ClientListener> _logger;
    private readonly object _clientListLock = new();
    private readonly List<Client> _clients = [];
    private readonly ClientConnectionCountPlugin _addressAdmission;
    private readonly IConnectServerSettings _connectServerSettings;
    private readonly IPacketHandler<Client> _packetHandler;
    private Listener? _listener;

    /// <summary>
    /// Initializes a new instance of the <see cref="ClientListener" /> class.
    /// </summary>
    /// <param name="connectServer">The connect server.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    public ClientListener(IConnectServer connectServer, ILoggerFactory loggerFactory)
    {
        this._loggerFactory = loggerFactory;
        this._connectServerSettings = connectServer.Settings;
        this._logger = this._loggerFactory.CreateLogger<ClientListener>();
        this._packetHandler = new ClientPacketHandler(connectServer, loggerFactory);
        this._addressAdmission = new ClientConnectionCountPlugin(
            this._connectServerSettings,
            this._loggerFactory.CreateLogger<ClientConnectionCountPlugin>());
        this.ClientSocketAcceptPlugins = new List<IAfterSocketAcceptPlugin>();
    }

    /// <summary>
    /// Occurs when the number of connected clients changed.
    /// </summary>
    public event EventHandler? ConnectedClientsChanged;

    /// <summary>
    /// Gets the current number of connected clients in a thread-safe manner.
    /// </summary>
    public int ConnectedClientCount
    {
        get
        {
            lock (this._clientListLock)
            {
                return this._clients.Count;
            }
        }
    }

    /// <summary>
    /// Gets the client socket accept plugins.
    /// </summary>
    public IList<IAfterSocketAcceptPlugin> ClientSocketAcceptPlugins { get; }

    /// <summary>
    /// Gets a thread-safe snapshot of the currently connected clients.
    /// </summary>
    /// <returns>The snapshot of connected clients.</returns>
    public IReadOnlyList<Client> GetClientsSnapshot()
    {
        lock (this._clientListLock)
        {
            return this._clients.ToList();
        }
    }

    /// <summary>
    /// Starts the listener.
    /// </summary>
    public void StartListener()
    {
        this._listener = new Listener(
            this._connectServerSettings.ClientListenerPort,
            null,
            null,
            this._loggerFactory);
        this._listener.ClientAccepting += this.OnClientAcceptingAsync;
        this._listener.ClientAccepted += this.OnClientAcceptedAsync;
        this._listener.Start(this._connectServerSettings.ListenerBacklog);

        this._logger.LogInformation(
            "Client Listener started, port {Port}",
            this._connectServerSettings.ClientListenerPort);
    }

    /// <summary>
    /// Stops the listener.
    /// </summary>
    public void StopListener()
    {
        this._listener?.Stop();
        this._logger.LogInformation("Client Listener stopped");
    }

    /// <summary>Initializes a transport accepted by the TCP listener.</summary>
    /// <param name="e">The connection handed off by the listener.</param>
    internal async ValueTask OnClientAcceptedAsync(ClientAcceptedEventArgs e)
    {
        var connection = e.AcceptedConnection;
        var client = this.CreateClient(connection);
        var registered = false;
        var initialized = false;
        try
        {
            connection.Disconnected += () =>
            {
                this.UnregisterClient(client);
                return ValueTask.CompletedTask;
            };
            registered = this.TryRegisterClient(client, out var currentCount);
            if (!registered)
            {
                return;
            }

            this._logger.LogDebug(
                "Client connected: {Endpoint}, current client count: {Count}",
                connection.EndPoint,
                currentCount);
            await client.SendHelloAsync().ConfigureAwait(false);
            if (!connection.Connected)
            {
                return;
            }

            _ = Task.Run(connection.BeginReceiveAsync);
            this.ConnectedClientsChanged?.Invoke(this, EventArgs.Empty);
            initialized = true;
        }
        finally
        {
            if (!initialized)
            {
                if (registered)
                {
                    this.UnregisterClient(client);
                }
                else
                {
                    client.Dispose();
                }
            }
        }
    }

    private ValueTask OnClientAcceptingAsync(ClientAcceptingEventArgs e)
    {
        foreach (var plugin in this.ClientSocketAcceptPlugins)
        {
            if (!plugin.OnAfterSocketAccept(e.AcceptingSocket))
            {
                e.Cancel = true;
                return ValueTask.CompletedTask;
            }
        }

        e.Cancel = !this._addressAdmission.OnAfterSocketAccept(e.AcceptingSocket);
        return ValueTask.CompletedTask;
    }

    private Client CreateClient(IConnection connection)
    {
        var endpoint = connection.EndPoint as IPEndPoint;
        return new Client(
            connection,
            this._connectServerSettings.Timeout,
            this._packetHandler,
            this._connectServerSettings.MaximumReceiveSize,
            this._loggerFactory.CreateLogger<Client>())
        {
            Address = endpoint?.Address ?? IPAddress.None,
            Port = endpoint?.Port ?? 0,
        };
    }

    private bool TryRegisterClient(Client client, out int currentCount)
    {
        lock (this._clientListLock)
        {
            currentCount = this._clients.Count;
            if (!client.Connection.Connected || !this._addressAdmission.TryRegister(client.Address))
            {
                return false;
            }

            try
            {
                this._clients.Add(client);
            }
            catch
            {
                this._addressAdmission.Unregister(client.Address);
                throw;
            }

            currentCount++;
            return true;
        }
    }

    private void UnregisterClient(Client client)
    {
        lock (this._clientListLock)
        {
            // Losing the list entry releases the slot once, even when startup and disconnect both unwind.
            if (!this._clients.Remove(client))
            {
                return;
            }

            this._addressAdmission.Unregister(client.Address);
        }

        using var disconnectedClient = client;
        this._logger.LogDebug("Connection to Client {Address}:{Port} disconnected.", client.Address, client.Port);
        this.ConnectedClientsChanged?.Invoke(this, EventArgs.Empty);
    }
}
