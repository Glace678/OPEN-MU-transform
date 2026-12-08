// <copyright file="RemotePlayer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView;

using System.Buffers;
using System.Net;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameServer.MessageHandler;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// A player that is playing through a remote connection.
/// </summary>
public class RemotePlayer : Player, IClientVersionProvider, IHasIpAddress
{
    private readonly byte[] _packetBuffer = new byte[0xFF];
    private readonly string? _ipAddress;
    private ClientVersion _clientVersion;
    private IConnection? _connection;

    /// <summary>
    /// Initializes a new instance of the <see cref="RemotePlayer"/> class.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    /// <param name="connection">The remote connection.</param>
    /// <param name="clientVersion">The expected client version of the connected player.</param>
    public RemotePlayer(IGameServerContext gameContext, IConnection connection, ClientVersion clientVersion)
        : base(gameContext)
    {
        this._connection = connection;
        this._clientVersion = clientVersion;
        this._ipAddress = ResolveIpAddress(connection.EndPoint);
        this.MainPacketHandler = new MainPacketHandlerPlugInContainer(
            this,
            gameContext.PlugInManager,
            gameContext.LoggerFactory);
        this.MainPacketHandler.Initialize();
        connection.PacketReceived += this.PacketReceivedAsync;
        connection.Disconnected += this.DisconnectAsync;
    }

    /// <inheritdoc />
    public event EventHandler? ClientVersionChanged;

    /// <inheritdoc />
    public string? IpAddress => this._ipAddress;

    /// <summary>
    /// Gets the game server context.
    /// </summary>
    public IGameServerContext GameServerContext => (IGameServerContext)this.GameContext;

    /// <inheritdoc />
    public ClientVersion ClientVersion
    {
        get => this._clientVersion;

        set
        {
            if (value == this.ClientVersion)
            {
                return;
            }

            this._clientVersion = value;
            this.ClientVersionChanged?.Invoke(this, EventArgs.Empty);
        }
    }

    /// <summary>
    /// Gets the connection.
    /// </summary>
    internal IConnection? Connection => Volatile.Read(ref this._connection);

    /// <summary>
    /// Gets the currently effective appearance serializer.
    /// </summary>
    internal IAppearanceSerializer AppearanceSerializer => this.ViewPlugIns.GetPlugIn<IAppearanceSerializer>()
        ?? throw new InvalidOperationException("No appearance serializer available.");

    /// <summary>
    /// Gets the currently effective item serializer.
    /// </summary>
    internal IItemSerializer ItemSerializer => this.ViewPlugIns.GetPlugIn<IItemSerializer>()
        ?? throw new InvalidOperationException("No item serializer available.");

    /// <summary>
    /// Gets the main packet handler.
    /// </summary>
    internal MainPacketHandlerPlugInContainer MainPacketHandler { get; }

    /// <inheritdoc />
    protected override bool IsPlayerStoreOpeningAfterEnterSupported => this.ClientVersion.Season > 100;

    /// <inheritdoc />
    protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer()
    {
        return new ViewPlugInContainer(this, this.ClientVersion, this.GameContext.PlugInManager);
    }

    /// <inheritdoc/>
    protected override async ValueTask InternalDisconnectAsync()
    {
        // Stop accepting incoming packets before world removal and final persistence save.
        if (this.Connection is { } activeConnection)
        {
            activeConnection.PacketReceived -= this.PacketReceivedAsync;
            activeConnection.Disconnected -= this.DisconnectAsync;
        }

        await base.InternalDisconnectAsync().ConfigureAwait(false);
        await this.DetachAndCloseConnectionAsync().ConfigureAwait(false);
    }

    /// <inheritdoc/>
    protected override async ValueTask DisposeAsyncCore()
    {
        await this.DetachAndCloseConnectionAsync().ConfigureAwait(false);
        this.MainPacketHandler.Dispose();
        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    private static string? ResolveIpAddress(EndPoint? endPoint)
    {
        if (endPoint is not IPEndPoint ipEndPoint)
        {
            return null;
        }

        var address = ipEndPoint.Address.IsIPv4MappedToIPv6
            ? ipEndPoint.Address.MapToIPv4()
            : ipEndPoint.Address;
        return address.ToString();
    }

    private async ValueTask DetachAndCloseConnectionAsync()
    {
        var connection = Interlocked.Exchange(ref this._connection, null);
        if (connection is null)
        {
            return;
        }

        connection.PacketReceived -= this.PacketReceivedAsync;
        connection.Disconnected -= this.DisconnectAsync;
        try
        {
            if (connection is Connection concreteConnection)
            {
                await concreteConnection.ClosePipesAsync().ConfigureAwait(false);
            }
            else
            {
                await connection.DisconnectAsync().ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            this.Logger.LogError(
                ex,
                "Error while disconnecting the connection of player {Player} during teardown.",
                this);
        }
        finally
        {
            connection.Dispose();
        }
    }

    /// <summary>
    /// Is getting called when a packet got received from the connection of the player.
    /// </summary>
    /// <param name="sequence">The packet.</param>
    private async ValueTask PacketReceivedAsync(ReadOnlySequence<byte> sequence)
    {
        if (this.IsDisconnecting
            || this.IsDisposing
            || this.IsDisposed
            || this.Connection is not { Connected: true } connection)
        {
            return;
        }

        using var loggingScope = this.Logger.BeginScope(
            ("GameServer", this.GameServerContext.Id),
            ("Connection", connection),
            ("Account", this.GetAccountName()),
            ("Character", this.GetSelectedCharacterName()));

        Memory<byte> buffer = Memory<byte>.Empty;
        try
        {
            IMemoryOwner<byte>? owner = null;
            if (sequence.Length <= this._packetBuffer.Length)
            {
                sequence.CopyTo(this._packetBuffer);
                buffer = this._packetBuffer.AsMemory(0, this._packetBuffer.GetPacketSize());
            }
            else
            {
                owner = MemoryPool<byte>.Shared.Rent((int)sequence.Length);
                buffer = owner.Memory[..(int)sequence.Length];
                sequence.CopyTo(buffer.Span);
            }

            try
            {
                if (this.Logger.IsEnabled(LogLevel.Debug))
                {
                    this.Logger.LogDebug("[C->S] {0}", buffer.ToArray().AsString());
                }

                await this.MainPacketHandler.HandlePacketAsync(this, buffer).ConfigureAwait(false);
            }
            finally
            {
                owner?.Dispose();
            }
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, $"Error while processing the message: {buffer.ToArray().AsString()}");
        }
    }

    private string GetAccountName()
    {
        return this.Account?.LoginName ?? string.Empty;
    }

    private string GetSelectedCharacterName()
    {
        return this.SelectedCharacter?.Name ?? string.Empty;
    }
}
