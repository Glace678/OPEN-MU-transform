// <copyright file="ClientConnectionCountPlugin.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Check and track admission capacity per IP address.
// Entry: Socket preflight, successful registration, and registration removal.
// Collaborators: ClientListener and ClientConnectionCounter.
// Invariant: Preflight never acquires capacity; the listener owns slot changes.
namespace MUnique.OpenMU.ConnectServer;

using System.Net;
using System.Net.Sockets;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Interfaces;

/// <summary>
/// Checks address capacity before accepting a socket and counts only registered clients.
/// </summary>
internal class ClientConnectionCountPlugin : IAfterSocketAcceptPlugin
{
    private readonly ILogger<ClientConnectionCountPlugin> _logger;
    private readonly ClientConnectionCounter _clientCounter;
    private readonly IConnectServerSettings _connectServerSettings;

    /// <summary>
    /// Initializes a new instance of the <see cref="ClientConnectionCountPlugin" /> class.
    /// </summary>
    /// <param name="connectServerSettings">The settings.</param>
    /// <param name="logger">The logger.</param>
    public ClientConnectionCountPlugin(
        IConnectServerSettings connectServerSettings,
        ILogger<ClientConnectionCountPlugin> logger)
    {
        this._connectServerSettings = connectServerSettings;
        this._logger = logger;
        this._clientCounter = new ClientConnectionCounter();
    }

    /// <inheritdoc/>
    public bool OnAfterSocketAccept(Socket socket)
    {
        var ipAddress = (socket.RemoteEndPoint as IPEndPoint)?.Address;
        if (ipAddress is null)
        {
            // should never happen - but who knows. In this case, we allow the connection.
            this._logger.LogDebug($"Non-IPEndPoint connected: {socket.RemoteEndPoint}.");
            return true;
        }

        // The transport does not exist yet, so nothing owns a slot at this point.
        return this.HasCapacity(ipAddress);
    }

    /// <summary>Claims an address slot while the listener holds its client list lock.</summary>
    /// <param name="address">The new client's address.</param>
    /// <returns>Whether the client can be registered.</returns>
    internal bool TryRegister(IPAddress address)
    {
        if (address.Equals(IPAddress.None))
        {
            return true;
        }

        if (!this.HasCapacity(address))
        {
            return false;
        }

        this._clientCounter.AddConnection(address);
        return true;
    }

    /// <summary>Releases the slot of a client removed from the listener's list.</summary>
    /// <param name="address">The former client's address.</param>
    internal void Unregister(IPAddress address)
    {
        if (!address.Equals(IPAddress.None))
        {
            this._clientCounter.RemoveConnection(address);
        }
    }

    private bool HasCapacity(IPAddress address)
    {
        if (this._connectServerSettings.CheckMaxConnectionsPerAddress
            && this._clientCounter.GetConnectionCount(address) >= this._connectServerSettings.MaxConnectionsPerAddress)
        {
            this._logger.LogWarning("Maximum Connections per IP reached: {Address}, connection refused.", address);
            return false;
        }

        return true;
    }
}
