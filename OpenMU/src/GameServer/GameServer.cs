// <copyright file="GameServer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer;

using System.Collections.Concurrent;
using System.ComponentModel;
using System.Runtime.CompilerServices;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Properties;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Guild;
using MUnique.OpenMU.GameLogic.Views.Login;
using MUnique.OpenMU.GameLogic.Views.Messenger;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network.Analyzer;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>
/// The game server to which game clients can connect.
/// </summary>
public sealed class GameServer
    : IGameServer, IDisposable, IAsyncDisposable, IGameServerContextProvider, IConnectionSource
{
    private readonly ILogger<GameServer> _logger;

    private readonly IGameServerContext _gameContext;

    private readonly ICollection<IGameServerListener> _listeners = new List<IGameServerListener>();

    private readonly AsyncLock _lifecycleLock = new();

    private readonly AdmissionGate _admissions = new();

    private readonly ConcurrentDictionary<Player, Task> _finishing = new();

    private ServerState _serverState;

    private bool _drained;

    /// <summary>
    /// Initializes a new instance of the <see cref="GameServer" /> class.
    /// </summary>
    /// <param name="gameServerDefinition">The game server definition.</param>
    /// <param name="guildServer">The guild server.</param>
    /// <param name="eventPublisher">The message publisher.</param>
    /// <param name="loginServer">The login server.</param>
    /// <param name="persistenceContextProvider">The persistence context provider.</param>
    /// <param name="friendServer">The friend server.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    /// <param name="plugInManager">The plug in manager.</param>
    /// <param name="changeMediator"> The change mediatior.</param>
    public GameServer(
        GameServerDefinition gameServerDefinition,
        IGuildServer guildServer,
        IEventPublisher eventPublisher,
        ILoginServer loginServer,
        IPersistenceContextProvider persistenceContextProvider,
        IFriendServer friendServer,
        ILoggerFactory loggerFactory,
        PlugInManager plugInManager,
        IConfigurationChangeMediator changeMediator)
    {
        this.Id = gameServerDefinition.ServerID;
        this.Description = gameServerDefinition.Description;
        this.ConfigurationId = gameServerDefinition.GetId();
        this._logger = loggerFactory.CreateLogger<GameServer>();
        try
        {
            var gameConfiguration = gameServerDefinition.GameConfiguration
                ?? throw Error.NotInitializedProperty(
                    gameServerDefinition,
                    nameof(gameServerDefinition.GameConfiguration));
            var dropGenerator = new DefaultDropGenerator(gameConfiguration, Rand.GetRandomizer());
            var mapInitializer = new GameServerMapInitializer(
                gameServerDefinition,
                loggerFactory.CreateLogger<GameServerMapInitializer>(),
                dropGenerator,
                changeMediator);
            this._gameContext = new GameServerContext(
                gameServerDefinition,
                guildServer,
                eventPublisher,
                loginServer,
                friendServer,
                persistenceContextProvider,
                mapInitializer,
                loggerFactory,
                plugInManager,
                dropGenerator,
                changeMediator);
            this._gameContext.GameMapCreated += (_, _) => this.OnPropertyChanged(nameof(this.Context));
            this._gameContext.GameMapRemoved += (_, _) => this.OnPropertyChanged(nameof(this.Context));
            mapInitializer.PlugInManager = this._gameContext.PlugInManager;
            mapInitializer.PathFinderPool = this._gameContext.PathFinderPool;
        }
        catch (Exception ex)
        {
            this._logger.LogCritical(ex, "Error during map initialization");
            throw;
        }
    }

    /// <inheritdoc />
    public event PropertyChangedEventHandler? PropertyChanged;

    /// <summary>
    /// Gets the identifier of the server.
    /// </summary>
    public byte Id { get; }

    /// <inheritdoc />
    public Guid ConfigurationId { get; }

    /// <inheritdoc/>
    public string Description { get; }

    /// <summary>
    /// Gets the server context.
    /// </summary>
    public IGameServerContext Context => this._gameContext;

    /// <inheritdoc/>
    public ServerState ServerState
    {
        get => this._serverState;
        set
        {
            if (this._serverState != value)
            {
                this._serverState = value;
                this.OnPropertyChanged();
            }
        }
    }

    /// <inheritdoc />
    public ServerType Type => ServerType.GameServer;

    /// <inheritdoc/>
    public int MaximumConnections => this.Context.ServerConfiguration.MaximumPlayers;

    /// <inheritdoc/>
    public int CurrentConnections => this.Context.PlayerCount;

    /// <inheritdoc/>
    int IManageableServer.Id => this.Id;

    /// <summary>
    /// Adds the listener.
    /// </summary>
    /// <param name="listener">The listener.</param>
    public void AddListener(IGameServerListener listener)
    {
        this._listeners.Add(listener);
        listener.PlayerConnected += this.OnPlayerConnectedAsync;
    }

    /// <inheritdoc />
    public async Task StartAsync(CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (this.ServerState == ServerState.Stopped)
        {
            await this.StartInternalAsync(cancellationToken).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public ValueTask StartAsync() => this.StartInternalAsync(CancellationToken.None);

    /// <inheritdoc />
    public Task StopAsync(CancellationToken cancellationToken)
        => this.ShutdownAsync(cancellationToken).AsTask();

    /// <inheritdoc/>
    public ValueTask ShutdownAsync() => this.ShutdownAsync(CancellationToken.None);

    /// <inheritdoc/>
    public async ValueTask GuildChatMessageAsync(uint guildId, string sender, string message)
    {
        string messageSend = message;

        if (!messageSend.StartsWith("@", StringComparison.InvariantCulture))
        {
            messageSend = "@" + message;
        }

        await this._gameContext.ForEachGuildPlayerAsync(
            guildId,
            player => player.InvokeViewPlugInAsync<IChatViewPlugIn>(
                p => p.ChatMessageAsync(messageSend, sender, ChatMessageType.Guild)).AsTask()).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask AllianceChatMessageAsync(uint guildId, string sender, string message)
    {
        string messageSend = message;

        if (!messageSend.StartsWith("@@", StringComparison.InvariantCulture))
        {
            messageSend = "@@" + message;
        }

        await this._gameContext.ForEachAlliancePlayerAsync(
            guildId,
            player => player.InvokeViewPlugInAsync<IChatViewPlugIn>(
                p => p.ChatMessageAsync(messageSend, sender, ChatMessageType.Alliance)).AsTask()).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask LetterReceivedAsync(LetterHeader letter)
    {
        if (letter.ReceiverName is null)
        {
            throw new InvalidOperationException("Letter ReceiverName must be provided.");
        }

        if (this._gameContext.GetPlayerByCharacterName(letter.ReceiverName) is not { } player)
        {
            return;
        }

        var receivingCharacter = player.SelectedCharacter;
        if (receivingCharacter is null || receivingCharacter.Letters.Contains(letter))
        {
            // We already know this letter, so we do nothing.
            // This usually never happens, but who knows...
            return;
        }

        // The loading and the update run in the recipient's persistence boundary, and the character
        // selection is validated again after each await: the player can log out or switch the
        // character while the letter is being loaded. The persisted letter id keeps the update
        // idempotent if the same letter is delivered twice.
        await player.RunPersistenceExclusiveAsync(async () =>
        {
            if (player.SelectedCharacter != receivingCharacter)
            {
                return;
            }

            // The letter we get here might not be of the right type to be attached
            // to the players context and letter collection.
            // So, we simply load it from the database.
            var loadedLetter = await player.PersistenceContext.GetByIdAsync<LetterHeader>(letter.Id).ConfigureAwait(false);
            if (loadedLetter is null)
            {
                // something went wrong here, this should never happen.
                this._logger.LogError("Couldn't find letter with id {0} on the database: {1}", letter.Id, letter);
                return;
            }

            if (player.SelectedCharacter != receivingCharacter || receivingCharacter.Letters.Contains(loadedLetter))
            {
                return;
            }

            var letterIndex = receivingCharacter.Letters.IndexOf(loadedLetter);
            if (letterIndex < 0)
            {
                letterIndex = receivingCharacter.Letters.Count;
                receivingCharacter.Letters.Add(loadedLetter);
            }

            await player.InvokeViewPlugInAsync<IAddToLetterListPlugIn>(
                p => p.AddToLetterListAsync(letter, (ushort)letterIndex, true)).ConfigureAwait(false);
        }).ConfigureAwait(false);
    }

    /// <inheritdoc />
    public async ValueTask<bool> DisconnectPlayerAsync(string playerName)
    {
        var player = this._gameContext.GetPlayerByCharacterName(playerName);
        if (player != null)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.DisconnectedByGameMaster)).ConfigureAwait(false);
            await player.DisconnectAsync().ConfigureAwait(false);
            return true;
        }

        return false;
    }

    /// <inheritdoc />
    public async ValueTask<bool> DisconnectAccountAsync(string accountName)
    {
        if (this._gameContext.OfflinePlayerManager.IsActive(accountName))
        {
            await this._gameContext.OfflinePlayerManager.StopAsync(accountName).ConfigureAwait(false);
            return true;
        }

        var players = await this._gameContext.GetPlayersAsync().ConfigureAwait(false);
        var player = players.FirstOrDefault(p => p.Account?.LoginName == accountName);
        if (player != null)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.DisconnectedByAdmin)).ConfigureAwait(false);
            await player.DisconnectAsync().ConfigureAwait(false);
            return true;
        }

        return false;
    }

    /// <inheritdoc />
    public async ValueTask<bool> BanPlayerAsync(string playerName)
    {
        var player = this._gameContext.GetPlayerByCharacterName(playerName);
        if (player?.Account is not null)
        {
            player.Account.State = AccountState.TemporarilyBanned;
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.TemporaryBanByGameMaster)).ConfigureAwait(false);
            await player.DisconnectAsync().ConfigureAwait(false);
            return true;
        }

        return false;
    }

    /// <inheritdoc />
    public async ValueTask AssignGuildToPlayerAsync(string characterName, GuildMemberStatus guildStatus)
    {
        var player = this._gameContext.GetPlayerByCharacterName(characterName);
        if (player is null)
        {
            return;
        }

        player.GuildStatus = guildStatus;
        await player.ForEachWorldObserverAsync<IAssignPlayersToGuildPlugIn>(
            p => p.AssignPlayerToGuildAsync(player, true),
            true).ConfigureAwait(false);
        await this.Context.RegisterGuildMemberAsync(player).ConfigureAwait(false);
    }

    /// <inheritdoc />
    public async ValueTask PlayerAlreadyLoggedInAsync(byte serverId, string loginName)
    {
        var players = await this._gameContext.GetPlayersAsync().ConfigureAwait(false);
        var affectedPlayer = players.FirstOrDefault(p => p.Account?.LoginName == loginName);

        if (affectedPlayer is not null)
        {
            await affectedPlayer.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.LoginAttemptWarning)).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public ValueTask SendGlobalMessageAsync(string message, MessageType messageType)
    {
        return this._gameContext.SendGlobalMessageAsync(message, messageType);
    }

    /// <inheritdoc/>
    public async ValueTask FriendRequestAsync(string requester, string receiver)
    {
        if (this._gameContext.GetPlayerByCharacterName(receiver) is { } player)
        {
            await player.InvokeViewPlugInAsync<IShowFriendRequestPlugIn>(p => p.ShowFriendRequestAsync(requester)).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public async ValueTask FriendOnlineStateChangedAsync(string player, string friend, int serverId)
    {
        if (this._gameContext.GetPlayerByCharacterName(player) is { } observerPlayer)
        {
            await observerPlayer.InvokeViewPlugInAsync<IFriendStateUpdatePlugIn>(
                p => p.FriendStateUpdateAsync(friend, serverId)).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public async ValueTask InitializeMessengerAsync(MessengerInitializationData initializationData)
    {
        if (this._gameContext.GetPlayerByCharacterName(initializationData.PlayerName) is { } player)
        {
            await player.InvokeViewPlugInAsync<IInitializeMessengerPlugIn>(p => p.InitializeMessengerAsync(
                initializationData, this.Context.Configuration.MaximumLetters)).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public async ValueTask ChatRoomCreatedAsync(ChatServerAuthenticationInfo authenticationInfo, string creatorName)
    {
        if (this._gameContext.GetPlayerByCharacterName(authenticationInfo.ClientName) is { } player)
        {
            await player.InvokeViewPlugInAsync<IChatRoomCreatedPlugIn>(
                p => p.ChatRoomCreatedAsync(authenticationInfo, creatorName, true)).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public async ValueTask GuildDeletedAsync(uint guildId)
    {
        await this._gameContext.ForEachGuildPlayerAsync(guildId, p => this.RemovePlayerFromGuildAsync(p, false)
            .AsTask()).ConfigureAwait(false);
        await this._gameContext.RemoveGuildAsync(guildId).ConfigureAwait(false);

        //// todo: alliance things?
    }

    /// <inheritdoc/>
    public async ValueTask GuildPlayerKickedAsync(string playerName)
    {
        var player = this._gameContext.GetPlayerByCharacterName(playerName);
        if (player is null)
        {
            return;
        }

        await this.RemovePlayerFromGuildAsync(player).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask AllianceCreatedAsync(uint masterGuildId, uint memberGuildId)
    {
        await this._gameContext.RefreshGuildInfoAsync(memberGuildId).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask AllianceDisbandedAsync(uint masterGuildId, uint memberGuildId)
    {
        await this._gameContext.RefreshGuildInfoAsync(memberGuildId).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask GuildHostilityChangedAsync(
        uint guildIdA,
        IReadOnlyList<uint> allianceGuildIdsA,
        uint guildIdB,
        IReadOnlyList<uint> allianceGuildIdsB,
        bool created)
    {
        this._gameContext.UpdateGuildHostility(guildIdA, allianceGuildIdsA, guildIdB, allianceGuildIdsB, created);
    }

    /// <inheritdoc />
    public async ValueTask<IReadOnlyList<ICapturedConnectionInfo>> GetConnectionsAsync()
    {
        var players = await this._gameContext.GetPlayersAsync().ConfigureAwait(false);
        return players
            .OfType<RemotePlayer>()
            .Select(player => player.Connection is { } connection
                ? new RemotePlayerConnectionInfo(player, connection, this.Id, this.Description)
                : null)
            .Where(info => info is not null)
            .Select(info => (ICapturedConnectionInfo)info!)
            .ToList();
    }

    /// <summary>
    /// Creates an instance of <see cref="ServerInfo"/> with the data of this instance.
    /// </summary>
    /// <returns>The created <see cref="ServerInfo"/>.</returns>
    public ServerInfo CreateServerInfo() => new(this.Id, this.Description, this.CurrentConnections, this.MaximumConnections);

    /// <inheritdoc/>
    public override string ToString()
    {
        return $"{this.Id} - [{this.Description}]";
    }

    /// <summary>
    /// Performs application-defined tasks associated with freeing, releasing, or resetting unmanaged resources.
    /// </summary>
    [System.Diagnostics.CodeAnalysis.SuppressMessage(
        "Microsoft.Usage",
        "CA2213:DisposableFieldsShouldBeDisposed",
        MessageId = "gameContext",
        Justification = "Null-conditional confuses the code analysis.")]
    [System.Diagnostics.CodeAnalysis.SuppressMessage(
        "Usage",
        "VSTHRD002:Avoid problematic synchronous waits",
        Justification = "IDisposable.Dispose bridges legacy synchronous callers to asynchronous GameContext teardown.")]
    public void Dispose()
    {
        this.DisposeAsync().AsTask().GetAwaiter().GetResult();
    }

    /// <inheritdoc />
    public async ValueTask DisposeAsync()
    {
        if (this._gameContext is IAsyncDisposable asyncDisposable)
        {
            await asyncDisposable.DisposeAsync().ConfigureAwait(false);
        }
        else
        {
            (this._gameContext as IDisposable)?.Dispose();
        }
    }

    private async ValueTask RemovePlayerFromGuildAsync(Player player, bool unregisterFromContext = true)
    {
        if (unregisterFromContext && player.GuildStatus?.GuildId is not null)
        {
            await this._gameContext.UnregisterGuildMemberAsync(player).ConfigureAwait(false);
        }

        await player.ForEachWorldObserverAsync<IPlayerLeftGuildPlugIn>(p => p.PlayerLeftGuildAsync(player), true).ConfigureAwait(false);
        player.GuildStatus = null;
        await player.InvokeViewPlugInAsync<IGuildKickResultPlugIn>(p => p.GuildKickResultAsync(
            GuildKickSuccess.KickSucceeded)).ConfigureAwait(false);
    }

    private async ValueTask StartInternalAsync(CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        using var lifecycle = await this._lifecycleLock.LockAsync(cancellationToken).ConfigureAwait(false);
        cancellationToken.ThrowIfCancellationRequested();
        if (this.ServerState == ServerState.Started)
        {
            return;
        }

        if (this.ServerState == ServerState.Stopping)
        {
            throw new InvalidOperationException("Complete the pending shutdown before restarting.");
        }

        this._drained = false;
        using var logScope = this._logger.BeginScope(("GameServer", this.Id));
        this.ServerState = ServerState.Starting;
        try
        {
            this._admissions.Open();
            this._gameContext.OfflinePlayerManager.OpenAdmission();
            foreach (var listener in this._listeners)
            {
                cancellationToken.ThrowIfCancellationRequested();
                await listener.StartAsync().AsTask().WaitAsync(cancellationToken).ConfigureAwait(false);
            }

            this.ServerState = ServerState.Started;
        }
        catch (Exception e)
        {
            var isCanceled = e is OperationCanceledException && cancellationToken.IsCancellationRequested;
            if (isCanceled)
            {
                this._logger.LogWarning("Server startup was canceled while starting listeners.");
            }
            else
            {
                this._logger.LogError(e, $"Could not start the server listeners: {e.Message}");
            }

            this.ServerState = ServerState.Stopping;
            var registrations = this._admissions.CloseAsync();
            foreach (var listener in this._listeners)
            {
                listener.Stop();
            }

            await registrations.ConfigureAwait(false);
            this._gameContext.StopPeriodicTasks();
            await this.DrainPlayersAsync(CancellationToken.None).ConfigureAwait(false);
            this._drained = true;
            this.ServerState = ServerState.Stopped;

            if (isCanceled)
            {
                throw;
            }
        }
    }

    private async ValueTask ShutdownAsync(CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        using var lifecycle = await this._lifecycleLock.LockAsync(cancellationToken).ConfigureAwait(false);
        if (this._drained && this._gameContext.PlayerCount == 0 && this._finishing.IsEmpty)
        {
            return;
        }

        using var logScope = this._logger.BeginScope(("GameServer", this.Id));
        this.ServerState = ServerState.Stopping;
        try
        {
            this._logger.LogInformation("Server is shutting down. Stopping listener...");
            var registrations = this._admissions.CloseAsync();
            foreach (var listener in this._listeners)
            {
                listener.Stop();
            }

            // Stop the periodic tasks (bot maintenance, invasions, castle siege, ...) BEFORE
            // disconnecting the players: otherwise a timer tick starting a maintenance pass races the
            // disconnect loop below on the same player instances (save vs. dispose).
            this._gameContext.StopPeriodicTasks();

            this._logger.LogInformation("Saving all open sessions...");
            await registrations.AsTask().WaitAsync(cancellationToken).ConfigureAwait(false);
            await this.DrainPlayersAsync(cancellationToken).ConfigureAwait(false);
            this._drained = true;

            this.ServerState = ServerState.Stopped;
            this._logger.LogInformation("Server has shut down.");
        }
        catch (OperationCanceledException)
        {
            this.ServerState = ServerState.Stopped;
            this._logger.LogWarning("Server shutdown was canceled before all sessions drained.");
            throw;
        }
    }

    private async ValueTask DrainPlayersAsync(CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        await this._gameContext.OfflinePlayerManager
            .CloseAndDrainAsync()
            .AsTask()
            .WaitAsync(cancellationToken)
            .ConfigureAwait(false);
        var players = await this._gameContext
            .GetPlayersAsync()
            .AsTask()
            .WaitAsync(cancellationToken)
            .ConfigureAwait(false);
        await players
            .Select(player => player.DisconnectAndWaitAsync().AsTask())
            .WhenAll()
            .WaitAsync(cancellationToken)
            .ConfigureAwait(false);

        // A remote session can already be absent from the player list while its final notification is pending.
        await Task.WhenAll(this._finishing.Values.ToArray()).WaitAsync(cancellationToken).ConfigureAwait(false);
        if (this._gameContext.PlayerCount != 0)
        {
            throw new InvalidOperationException("Shutdown did not finish: registered sessions still remain.");
        }
    }

    private async ValueTask OnPlayerConnectedAsync(PlayerConnectedEventArgs e)
    {
        var player = e.ConntectedPlayer;
        if (!this._admissions.TryEnter())
        {
            e.CompleteAdmissionReservation();
            await player.DisposeAsync().ConfigureAwait(false);
            return;
        }

        try
        {
            await this.RegisterPlayerAsync(player, e.CompleteAdmissionReservation).ConfigureAwait(false);
        }
        catch
        {
            e.CompleteAdmissionReservation();
            await player.DisposeAsync().ConfigureAwait(false);
            throw;
        }
        finally
        {
            this._admissions.Exit();
        }
    }

    private async ValueTask RegisterPlayerAsync(Player player, Action? onSlotReserved = null)
    {
        player.PlayerDisconnected += this.OnPlayerDisconnectedAsync;
        await this._gameContext.AddPlayerAsync(player).ConfigureAwait(false);
        onSlotReserved?.Invoke();

        var loginWindowShown = false;
        try
        {
            if (player.ViewPlugIns.GetPlugIn<IShowLoginWindowPlugIn>() is { } loginWindowPlugIn)
            {
                await loginWindowPlugIn.ShowLoginWindowAsync().ConfigureAwait(false);
            }

            loginWindowShown = true;
        }
        catch (Exception ex)
        {
            this._logger.LogDebug(ex, "Failed to send login window to newly connected player {Player}.", player);
        }

        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        if (!loginWindowShown || player is RemotePlayer { Connection: null or { Connected: false } })
        {
            await player.DisconnectAsync().ConfigureAwait(false);
            return;
        }

        this.OnPropertyChanged(nameof(this.CurrentConnections));
    }

    private async Task ReleaseFinishedSessionAsync(Player player, Task teardown)
    {
        try
        {
            await teardown.ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Session teardown failed for {Player}.", player);
        }
        finally
        {
            this._finishing.TryRemove(player, out _);
        }
    }

    private async ValueTask OnPlayerDisconnectedAsync(Player remotePlayer)
    {
        var teardown = remotePlayer.DisconnectAndWaitAsync().AsTask();
        if (this._finishing.TryAdd(remotePlayer, teardown))
        {
            _ = this.ReleaseFinishedSessionAsync(remotePlayer, teardown);
        }

        remotePlayer.PlayerDisconnected -= this.OnPlayerDisconnectedAsync;
        if (!remotePlayer.IsTemplatePlayer)
        {
            await this.SetOfflineAtLoginServerAsync(remotePlayer).ConfigureAwait(false);
        }

        await remotePlayer.DisposeAsync().ConfigureAwait(false);
        this.OnPropertyChanged(nameof(this.CurrentConnections));
    }

    private async ValueTask SetOfflineAtLoginServerAsync(Player player)
    {
        try
        {
            if (player.Account?.LoginName is { } loginName)
            {
                await this.Context.LoginServer.LogOffAsync(loginName, this.Id).ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Couldn't set offline state at login server. Player: {Player}", player);
        }
    }

    private void OnPropertyChanged([CallerMemberName] string? propertyName = null)
    {
        this.PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }
}
