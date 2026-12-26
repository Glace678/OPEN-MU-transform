// <copyright file="RemotePlayer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView;

using System.Buffers;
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

    private readonly object _boxedGameServerId;

    private readonly string? _ipAddress;

    private ClientVersion _clientVersion;

    private KeyValuePair<string, object>[]? _packetLoggingScope;

    private IConnection? _packetScopeConnection;

    private MUnique.OpenMU.DataModel.Entities.Account? _packetScopeAccount;

    private MUnique.OpenMU.DataModel.Entities.Character? _packetScopeCharacter;

    private string? _packetScopeAccountName;

    private string? _packetScopeCharacterName;

    /// <summary>
    /// Initializes a new instance of the <see cref="RemotePlayer"/> class.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    /// <param name="connection">The remote connection.</param>
    /// <param name="clientVersion">The expected client version of the connected player.</param>
    public RemotePlayer(IGameServerContext gameContext, IConnection connection, ClientVersion clientVersion)
        : base(gameContext)
    {
        this._boxedGameServerId = gameContext.Id;
        this.Connection = connection;
        this._clientVersion = clientVersion;
        this._ipAddress = connection.EndPoint is System.Net.IPEndPoint ipEndPoint
            ? (ipEndPoint.Address.IsIPv4MappedToIPv6 ? ipEndPoint.Address.MapToIPv4() : ipEndPoint.Address).ToString()
            : null;
        this.MainPacketHandler = new MainPacketHandlerPlugInContainer(this, gameContext.PlugInManager, gameContext.LoggerFactory);
        this.MainPacketHandler.Initialize();
        this.Connection!.PacketReceived += this.PacketReceivedAsync;
        this.Connection!.Disconnected += this.DisconnectAsync;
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
    internal IConnection? Connection { get; private set; }

    /// <summary>
    /// Gets the currently effective appearance serializer.
    /// </summary>
    internal IAppearanceSerializer AppearanceSerializer => this.ViewPlugIns.GetPlugIn<IAppearanceSerializer>()
        ?? throw new Exception("No appearance serializer available.");

    /// <summary>
    /// Gets the currently effective item serializer.
    /// </summary>
    internal IItemSerializer ItemSerializer => this.ViewPlugIns.GetPlugIn<IItemSerializer>()
        ?? throw new Exception("No item serializer available.");

    /// <summary>
    /// Gets the main packet handler.
    /// </summary>
    /// <value>
    /// The main packet handler.
    /// </value>
    internal MainPacketHandlerPlugInContainer MainPacketHandler { get; }

    /// <summary>
    /// Gets the memory pool used for incoming packets larger than the inline buffer.
    /// </summary>
    internal MemoryPool<byte> PacketMemoryPool { get; init; } = MemoryPool<byte>.Shared;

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
        await base.InternalDisconnectAsync().ConfigureAwait(false);
        if (this.Connection is { Connected: true })
        {
            await this.Connection.DisconnectAsync().ConfigureAwait(false);
            this.Connection.Dispose();
            this.Connection = null;
        }
    }

    /// <inheritdoc/>
    protected override async ValueTask DisposeAsyncCore()
    {
        // The teardown above only reaches the connection when the base teardown succeeded - a throw
        // out of it (which DisconnectAsync catches and continues from) would otherwise leave the
        // player disposed while its socket stays open with the packet handler still subscribed,
        // feeding client packets into the disposed player until the client gives up. And once the
        // player state advanced to Finished, the connection's own Disconnected -> DisconnectAsync
        // callback can no longer run the teardown either - so the disposal is the last place which
        // can still close it.
        if (this.Connection is { } connection)
        {
            this.Connection = null;
            connection.PacketReceived -= this.PacketReceivedAsync;
            connection.Disconnected -= this.DisconnectAsync;
            try
            {
                if (connection.Connected)
                {
                    await connection.DisconnectAsync().ConfigureAwait(false);
                }
            }
            catch (Exception ex)
            {
                this.Logger.LogError(ex, "Error while disconnecting the connection of player {Player} during disposal.", this);
            }
            finally
            {
                connection.Dispose();
            }
        }

        this.MainPacketHandler.Dispose();
        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    /// <summary>
    /// Is getting called when a packet got received from the connection of the player.
    /// </summary>
    /// <param name="sequence">The packet.</param>
    private async ValueTask PacketReceivedAsync(ReadOnlySequence<byte> sequence)
    {
        using var loggingScope = this.Logger.BeginScope(this.GetPacketLoggingScope());

        var packetLength = (int)sequence.Length;
        Memory<byte> buffer = Memory<byte>.Empty;
        IMemoryOwner<byte>? owner = null;
        try
        {
            if (packetLength <= this._packetBuffer.Length)
            {
                sequence.CopyTo(this._packetBuffer);
                buffer = this._packetBuffer.AsMemory(0, packetLength);
            }
            else
            {
                owner = this.PacketMemoryPool.Rent(packetLength);
                buffer = owner.Memory[..packetLength];
                sequence.CopyTo(buffer.Span);
            }

            if (this.Logger.IsEnabled(LogLevel.Debug))
            {
                this.Logger.LogDebug("[C->S] {Packet}", buffer.ToArray().AsString());
            }

            await this.MainPacketHandler.HandlePacketAsync(this, buffer).ConfigureAwait(false);
        }
        catch (OperationCanceledException ex)
        {
            if (this.Logger.IsEnabled(LogLevel.Debug))
            {
                this.Logger.LogDebug(ex, "Packet processing was canceled.");
            }
        }
        catch (Exception ex)
        {
            if (this.Logger.IsEnabled(LogLevel.Error))
            {
                this.Logger.LogError(ex, "Error while processing the message: {Packet}", buffer.ToArray().AsString());
            }
        }
        finally
        {
            owner?.Dispose();
        }
    }

    private KeyValuePair<string, object>[] GetPacketLoggingScope()
    {
        var connection = this.Connection;
        var account = this.Account;
        var character = this.SelectedCharacter;
        var accountName = account?.LoginName ?? string.Empty;
        var characterName = character?.Name ?? string.Empty;
        var scope = this._packetLoggingScope;
        if (scope is not null
            && ReferenceEquals(this._packetScopeConnection, connection)
            && ReferenceEquals(this._packetScopeAccount, account)
            && ReferenceEquals(this._packetScopeCharacter, character)
            && string.Equals(this._packetScopeAccountName, accountName, StringComparison.Ordinal)
            && string.Equals(this._packetScopeCharacterName, characterName, StringComparison.Ordinal))
        {
            return scope;
        }

        scope =
        [
            new KeyValuePair<string, object>("GameServer", this._boxedGameServerId),
            new KeyValuePair<string, object>("Connection", connection!),
            new KeyValuePair<string, object>("Account", accountName),
            new KeyValuePair<string, object>("Character", characterName),
        ];
        this._packetScopeConnection = connection;
        this._packetScopeAccount = account;
        this._packetScopeCharacter = character;
        this._packetScopeAccountName = accountName;
        this._packetScopeCharacterName = characterName;
        this._packetLoggingScope = scope;
        return scope;
    }
}