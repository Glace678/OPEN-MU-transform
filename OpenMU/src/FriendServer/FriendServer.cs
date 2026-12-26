// <copyright file="FriendServer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.FriendServer;

using System.Collections.Concurrent;
using System.Collections.Immutable;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;

/// <summary>
/// The friend server which manages the friend list with chat and letter system.
/// </summary>
public partial class FriendServer : IFriendServer
{
    private readonly IPersistenceContextProvider _persistenceContextProvider;
    private readonly ILogger<FriendServer> _logger;
    private readonly IFriendNotifier _friendNotifier;
    private readonly IChatServer _chatServer;
    private readonly AsyncLock[] _playerStateLocks = Enumerable.Range(0, 64).Select(_ => new AsyncLock()).ToArray();

    /// <summary>
    /// Initializes a new instance of the <see cref="FriendServer" /> class.
    /// </summary>
    /// <param name="friendNotifier">The friend notifier.</param>
    /// <param name="chatServer">The chat server.</param>
    /// <param name="persistenceContextProvider">The persistence context provider.</param>
    /// <param name="logger">The logger.</param>
    public FriendServer(IFriendNotifier friendNotifier, IChatServer chatServer,
        IPersistenceContextProvider persistenceContextProvider, ILogger<FriendServer> logger)
    {
        this._friendNotifier = friendNotifier;
        this._chatServer = chatServer;
        this._persistenceContextProvider = persistenceContextProvider;
        this._logger = logger;
        this.OnlineFriends = new ConcurrentDictionary<string, OnlineFriend>();
    }

    /// <summary>
    /// Gets the server id which represents being offline.
    /// </summary>
    public static int OfflineServerId { get; } = (int)SpecialServerId.Offline;

    /// <summary>
    /// Gets the server id which represents being invisible (=offline to other players).
    /// </summary>
    public static int InvisibleServerId { get; } = (int)SpecialServerId.Invisible;

    /// <summary>
    /// Gets the online friends dictionary. The key is the name of the character of the corresponding OnlineFriend object.
    /// </summary>
    protected ConcurrentDictionary<string, OnlineFriend> OnlineFriends { get; }

    /// <inheritdoc/>
    public ValueTask ForwardLetterAsync(LetterHeader letter)
    {
        return this._friendNotifier.LetterReceivedAsync(letter);
    }

    /// <inheritdoc/>
    public async ValueTask<bool> FriendRequestAsync(string playerName, string friendName)
    {
        using var pair = await this.LockFriendPairAsync(playerName, friendName).ConfigureAwait(false);
        var saveSuccess = true;
        bool friendIsNew;
        bool shouldNotify;
        using (var context = this._persistenceContextProvider.CreateNewFriendServerContext())
        {
            var friend = await context.GetFriendByNamesAsync(playerName, friendName).ConfigureAwait(false);
            friendIsNew = friend is null;
            if (friendIsNew)
            {
                try
                {
                    friend = await context.CreateNewFriendAsync(playerName, friendName).ConfigureAwait(false);
                }
                catch (InvalidOperationException ex)
                {
                    this._logger.LogWarning(
                        ex,
                        "Cannot create friend request from {PlayerName} to {FriendName}.",
                        playerName,
                        friendName);
                    return false;
                }

                friend.Accepted = false;
                friend.RequestOpen = true;
                saveSuccess = await context.SaveChangesAsync().ConfigureAwait(false);
            }

            if (friend is { Accepted: false, RequestOpen: false })
            {
                friend.RequestOpen = true;
                saveSuccess = await context.SaveChangesAsync().ConfigureAwait(false);
            }

            shouldNotify = friendIsNew || friend?.Accepted == false;
        }

        if (saveSuccess && shouldNotify && this.OnlineFriends.TryGetValue(friendName, out var onlineFriend))
        {
            // Friend is online, so we directly send him a request.
            await this._friendNotifier.FriendRequestAsync(playerName, friendName, onlineFriend.ServerId).ConfigureAwait(false);
        }

        return friendIsNew && saveSuccess;
    }

    /// <inheritdoc/>
    public async ValueTask<bool> IsFriendAsync(string characterName, string friendName)
    {
        using var pair = await this.LockFriendPairAsync(characterName, friendName).ConfigureAwait(false);
        if (this.OnlineFriends.TryGetValue(characterName, out var player)
            && this.OnlineFriends.TryGetValue(friendName, out var friend))
        {
            return player.HasSubscriber(friend);
        }

        using var context = this._persistenceContextProvider.CreateNewFriendServerContext();
        var friendEntry = await context.GetFriendByNamesAsync(characterName, friendName).ConfigureAwait(false);
        return friendEntry?.Accepted == true;
    }

    /// <inheritdoc/>
    public async ValueTask DeleteFriendAsync(string playerName, string friendName)
    {
        using var pair = await this.LockFriendPairAsync(playerName, friendName).ConfigureAwait(false);
        using var context = this._persistenceContextProvider.CreateNewFriendServerContext();
        await context.DeleteBothDirectionsAsync(playerName, friendName).ConfigureAwait(false);
        if (this.OnlineFriends.TryGetValue(playerName, out var player)
            && this.OnlineFriends.TryGetValue(friendName, out var friend))
        {
            player.RemoveSubscriber(friend);
            friend.RemoveSubscriber(player);
        }
    }

    /// <inheritdoc/>
    public async ValueTask FriendResponseAsync(string characterName, string friendName, bool accepted)
    {
        using var pair = await this.LockFriendPairAsync(characterName, friendName).ConfigureAwait(false);
        using var context = this._persistenceContextProvider.CreateNewFriendServerContext();
#pragma warning disable S2234 // The parameters are passed correctly
        var requester = await context.GetFriendByNamesAsync(friendName, characterName).ConfigureAwait(false);
#pragma warning restore S2234
        if (requester is not { RequestOpen: true })
        {
            return;
        }

        requester.RequestOpen = false;
        requester.Accepted = accepted;

        if (accepted)
        {
            Friend responder;
            try
            {
                responder = await context.GetFriendByNamesAsync(characterName, friendName).ConfigureAwait(false)
                    ?? await context.CreateNewFriendAsync(characterName, friendName).ConfigureAwait(false);
            }
            catch (InvalidOperationException ex)
            {
                this._logger.LogWarning(
                    ex,
                    "Cannot accept friend request between {CharacterName} and {FriendName}.",
                    characterName,
                    friendName);
                return;
            }

            responder.RequestOpen = false;
            responder.Accepted = true;
        }

        if (await context.SaveChangesAsync().ConfigureAwait(false) && accepted)
        {
            this.ConnectOnlineFriends(characterName, friendName);
        }
    }

    /// <inheritdoc/>
    public async ValueTask CreateChatRoomAsync(string playerName, string friendName)
    {
        if (!this.OnlineFriends.TryGetValue(playerName, out var player))
        {
            return;
        }

        if (!this.OnlineFriends.TryGetValue(friendName, out var friend))
        {
            return;
        }

        if (!friend.HasSubscriber(player))
        {
            return;
        }

        // TODO: Remove direct dependency to the chat server.
        //       Instead of calling the chat server directly here, we could publish a request
        //       to create the chat room to an pub/sub-system. An available chat server could then
        //       process the request and notify the corresponding game servers.
        ushort roomId;
        try
        {
            roomId = await this._chatServer.CreateChatRoomAsync().ConfigureAwait(false);
        }
        catch
        {
            return;
        }
        if (await this._chatServer.RegisterClientAsync(roomId, playerName).ConfigureAwait(false) is { } authenticationInfoPlayer)
        {
            await this._friendNotifier.ChatRoomCreatedAsync(player.ServerId, authenticationInfoPlayer, friendName).ConfigureAwait(false);
        }

        if (await this._chatServer.RegisterClientAsync(roomId, friendName).ConfigureAwait(false) is { } authenticationInfoFriend)
        {
            await this._friendNotifier.ChatRoomCreatedAsync(friend.ServerId, authenticationInfoFriend, playerName).ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    public async ValueTask<bool> InviteFriendToChatRoomAsync(string playerName, string friendName, ushort roomId)
    {
        if (!this.OnlineFriends.TryGetValue(playerName, out var player))
        {
            return false;
        }

        if (!this.OnlineFriends.TryGetValue(friendName, out var friend))
        {
            return false;
        }

        if (!friend.HasSubscriber(player))
        {
            return false;
        }

        if (friend.IsInvisibleOrOffline)
        {
            return false;
        }

        var authenticationInfoFriend = await this._chatServer.RegisterClientAsync(roomId, friendName).ConfigureAwait(false);
        if (authenticationInfoFriend is not null)
        {
            await this._friendNotifier.ChatRoomCreatedAsync(friend.ServerId, authenticationInfoFriend, playerName).ConfigureAwait(false);
            return true;
        }

        return false;
    }
}
