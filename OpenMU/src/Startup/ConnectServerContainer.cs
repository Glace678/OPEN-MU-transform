// <copyright file="ConnectServerContainer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Startup;

using System.Collections;
using System.Threading;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.ConnectServer;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;

/// <summary>
/// A container which keeps all <see cref="Interfaces.IConnectServer"/>s in one <see cref="IHostedService"/>.
/// </summary>
public class ConnectServerContainer
    : ServerContainerBase, IEnumerable<IConnectServer>, IConnectServerInstanceManager
{
    private readonly IList<IManageableServer> _servers;
    private readonly IPersistenceContextProvider _persistenceContextProvider;
    private readonly ILogger<ConnectServerContainer> _logger;
    private readonly ConnectServerFactory _connectServerFactory;
    private readonly IList<IConnectServer> _connectServers = new List<IConnectServer>();
    private readonly Dictionary<GameClientDefinition, MulticastConnectionServerStateObserver> _observers = new();

    /// <summary>
    /// Initializes a new instance of the <see cref="ConnectServerContainer" /> class.
    /// </summary>
    /// <param name="servers">The servers.</param>
    /// <param name="persistenceContextProvider">The persistence context provider.</param>
    /// <param name="logger">The logger.</param>
    /// <param name="connectServerFactory">The connect server factory.</param>
    /// <param name="setupService">The setup service.</param>
    public ConnectServerContainer(
        IList<IManageableServer> servers,
        IPersistenceContextProvider persistenceContextProvider,
        ILogger<ConnectServerContainer> logger,
        ConnectServerFactory connectServerFactory,
        SetupService setupService)
        : base(setupService, logger)
    {
        this._servers = servers;
        this._persistenceContextProvider = persistenceContextProvider;
        this._logger = logger;
        this._connectServerFactory = connectServerFactory;
    }

    /// <inheritdoc />
    public async ValueTask InitializeConnectServerAsync(Guid connectServerDefinitionId)
    {
        using var persistenceContext = this._persistenceContextProvider.CreateNewConfigurationContext();
        var definition = await persistenceContext
            .GetByIdAsync<ConnectServerDefinition>(connectServerDefinitionId)
            .ConfigureAwait(false);

        var newConnectServer = this.InitializeConnectServer(
            definition ?? throw new InvalidOperationException(
                $"ConnectServerDefinition with id {connectServerDefinitionId} was not found."));
        if (this._observers.TryGetValue(definition.Client!, out var observer))
        {
            observer.PullRegistrations(newConnectServer);
        }
    }

    /// <inheritdoc />
    public async ValueTask RemoveConnectServerAsync(Guid connectServerDefinitionId)
    {
        var connectServer = this._connectServers
            .FirstOrDefault(server => server.ConfigurationId == connectServerDefinitionId)
            ?? throw new InvalidOperationException(
                $"ConnectServer with Definition with id {connectServerDefinitionId} was not found.");
        await connectServer.StopAsync(default).ConfigureAwait(false);
        foreach (var observer in this._observers.Values)
        {
            observer.RemoveObserver(connectServer);
        }

        this._connectServers.Remove(connectServer);
        this._servers.Remove(connectServer);
        (connectServer as IDisposable)?.Dispose();
    }

    /// <summary>
    /// Gets the observer.
    /// </summary>
    /// <param name="gameClient">The game client.</param>
    /// <returns>The observer for the client.</returns>
    public IGameServerStateObserver GetObserver(GameClientDefinition gameClient)
    {
        if (!this._observers.TryGetValue(gameClient, out var observer))
        {
            observer = new MulticastConnectionServerStateObserver();
            this._observers[gameClient] = observer;
        }

        return observer;
    }

    /// <inheritdoc />
    public IEnumerator<IConnectServer> GetEnumerator()
    {
        return this._connectServers.GetEnumerator();
    }

    /// <inheritdoc />
    IEnumerator IEnumerable.GetEnumerator()
    {
        return this.GetEnumerator();
    }

    /// <inheritdoc />
    protected override async Task StartListenersAsync(CancellationToken cancellationToken)
    {
        foreach (var server in this._connectServers)
        {
            await server.StartAsync(cancellationToken).ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    protected override async Task StartInnerAsync(CancellationToken cancellationToken)
    {
        using var persistenceContext = this._persistenceContextProvider.CreateNewConfigurationContext();
        var definitions = await persistenceContext.GetAsync<ConnectServerDefinition>(cancellationToken)
            .ConfigureAwait(false);
        foreach (var connectServerDefinition in definitions)
        {
            this.InitializeConnectServer(connectServerDefinition);
        }
    }

    /// <inheritdoc />
    protected override async Task StopInnerAsync(CancellationToken cancellationToken)
    {
        var snapshot = this._connectServers.ToList();
        await Task.WhenAll(snapshot.Select(server => this.StopConnectServerSafeAsync(server, cancellationToken)))
            .ConfigureAwait(false);

        foreach (var connectServer in snapshot)
        {
            foreach (var observer in this._observers.Values)
            {
                observer.RemoveObserver(connectServer);
            }

            this._connectServers.Remove(connectServer);
            this._servers.Remove(connectServer);
            (connectServer as IDisposable)?.Dispose();
        }

        this._connectServers.Clear();
    }

    private async Task StopConnectServerSafeAsync(IConnectServer connectServer, CancellationToken cancellationToken)
    {
        try
        {
            await connectServer.StopAsync(cancellationToken).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error stopping connect server {Server}.", connectServer.Description);
        }
    }

    private IConnectServer InitializeConnectServer(ConnectServerDefinition connectServerDefinition)
    {
        var connectServer = this._connectServerFactory.CreateConnectServer(connectServerDefinition);
        this._servers.Add(connectServer);
        this._connectServers.Add(connectServer);
        var client = connectServerDefinition.Client!;
        if (!this._observers.TryGetValue(client, out var observer))
        {
            observer = new MulticastConnectionServerStateObserver();
            this._observers[client] = observer;
        }

        observer.AddObserver(connectServer);
        return connectServer;
    }
}
