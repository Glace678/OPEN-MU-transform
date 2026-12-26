// <copyright file="FriendServerTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.FriendServer;

namespace MUnique.OpenMU.Tests;

using Moq;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.InMemory;

/// <summary>
/// Tests for the friend server.
/// </summary>
[TestFixture]
public sealed class FriendServerTest
{
    private Character _player1 = null!;
    private Character _player2 = null!;
    private Mock<IGameServer> _gameServer1 = null!;
    private Mock<IGameServer> _gameServer2 = null!;
    private IFriendServer _friendServer = null!;

    private InMemoryPersistenceContextProvider _persistenceContextProvider = null!;

    /// <summary>
    /// Sets up the environment with 2 game servers.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        this._gameServer1 = new Mock<IGameServer>();
        this._gameServer1.Setup(gs => gs.Id).Returns(1);
        this._gameServer2 = new Mock<IGameServer>();
        this._gameServer2.Setup(gs => gs.Id).Returns(2);

        var gameServers = new Dictionary<int, IGameServer>
        {
            { this._gameServer1.Object.Id, this._gameServer1.Object },
            { this._gameServer2.Object.Id, this._gameServer2.Object },
        };
        this._persistenceContextProvider = new InMemoryPersistenceContextProvider();
        var notifier = new FriendNotifierToGameServer(gameServers); // todo: mock this
        this._friendServer = new FriendServer.FriendServer(notifier, new Mock<IChatServer>().Object, this._persistenceContextProvider, NullLogger<FriendServer.FriendServer>.Instance);
        var context = this._persistenceContextProvider.CreateNewContext();
        this._player1 = context.CreateNew<Character>();
        this._player1.Name = "player1";
        this._player2 = context.CreateNew<Character>();
        this._player2.Name = "player2";
    }

    /// <summary>
    /// Tests what happens when a player adds a friend, while the friend is offline.
    /// The player should have a friend list entry.
    /// </summary>
    [Test]
    public async ValueTask FriendAddRequestOfflineAsync()
    {
        await this.PlayerEnteredGameAsync(this._player1.Id, this._player1.Name, this._gameServer1.Object.Id).ConfigureAwait(false);
        var added = await this._friendServer.FriendRequestAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);
        Assert.That(added, Is.True);
        this._gameServer2.Verify(g => g.FriendRequestAsync(this._player1.Name, this._player2.Name), Times.Never);
        await this.CheckFriendItemsAfterRequestAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Tests what happens when a player adds a friend, while the friend is online.
    /// The online friend should have got a friend request, the player should have a friend list entry.
    /// </summary>
    [Test]
    public async ValueTask FriendAddRequestOnlineAsync()
    {
        await this.PlayerEnteredGameAsync(this._player1.Id, this._player1.Name, this._gameServer1.Object.Id).ConfigureAwait(false);
        await this.PlayerEnteredGameAsync(this._player2.Id, this._player2.Name, this._gameServer2.Object.Id).ConfigureAwait(false);
        var added = await this._friendServer.FriendRequestAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);
        Assert.That(added, Is.True);
        this._gameServer2.Verify(g => g.FriendRequestAsync(this._player1.Name, this._player2.Name), Times.Once);

        await this.CheckFriendItemsAfterRequestAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Tests if a friend is not added twice when the player sends two friend requests for the same friend.
    /// </summary>
    [Test]
    public async ValueTask FriendAddRequestRepeatedAsync()
    {
        await this.PlayerEnteredGameAsync(this._player1.Id, this._player1.Name, this._gameServer1.Object.Id).ConfigureAwait(false);
        await this.PlayerEnteredGameAsync(this._player2.Id, this._player2.Name, this._gameServer2.Object.Id).ConfigureAwait(false);

        var added = await this._friendServer.FriendRequestAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);
        Assert.That(added, Is.True);
        var notAdded = await this._friendServer.FriendRequestAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);
        Assert.That(notAdded, Is.False);

        this._gameServer2.Verify(g => g.FriendRequestAsync(this._player1.Name, this._player2.Name), Times.Exactly(2));
    }

    /// <summary>
    /// Tests if both friends have each other in the friend list with visible server number, after the friend accepted friendship.
    /// </summary>
    [Test]
    public async ValueTask FriendAddRequestAcceptAsync()
    {
        await this.PlayerEnteredGameAsync(this._player1.Id, this._player1.Name, this._gameServer1.Object.Id).ConfigureAwait(false);
        await this.PlayerEnteredGameAsync(this._player2.Id, this._player2.Name, this._gameServer2.Object.Id).ConfigureAwait(false);

        await this._friendServer.FriendRequestAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);

        await this._friendServer.FriendResponseAsync(this._player2.Name, this._player1.Name, true).ConfigureAwait(false);
        this._gameServer1.Verify(g => g.FriendOnlineStateChangedAsync(this._player1.Name, this._player2.Name, this._gameServer2.Object.Id), Times.AtLeastOnce);
        this._gameServer2.Verify(g => g.FriendOnlineStateChangedAsync(this._player2.Name, this._player1.Name, this._gameServer1.Object.Id), Times.AtLeastOnce);

        var context = this._persistenceContextProvider.CreateNewFriendServerContext();
        var friendItem1 = (await context.GetFriendsAsync(this._player1.Id).ConfigureAwait(false)).FirstOrDefault();
        Assert.That(friendItem1, Is.Not.Null);
        Assert.That(friendItem1!.CharacterName, Is.EqualTo(this._player1.Name));
        Assert.That(friendItem1.FriendName, Is.EqualTo(this._player2.Name));
        Assert.That(friendItem1.RequestOpen, Is.False);
        Assert.That(friendItem1.Accepted, Is.True);

        var friendItem2 = (await context.GetFriendsAsync(this._player2.Id).ConfigureAwait(false)).FirstOrDefault();
        Assert.That(friendItem2, Is.Not.Null);
        Assert.That(friendItem2!.CharacterName, Is.EqualTo(this._player2.Name));
        Assert.That(friendItem2.FriendName, Is.EqualTo(this._player1.Name));
        Assert.That(friendItem2.RequestOpen, Is.False);
        Assert.That(friendItem2.Accepted, Is.True);
    }

    /// <summary>
    /// Tests if the player has the friend in his friendlist, but unaccepted.
    /// Also checks if the friend which declined, does not get the friend list entry.
    /// </summary>
    [Test]
    public async ValueTask FriendAddRequestDeclineAsync()
    {
        await this.PlayerEnteredGameAsync(this._player1.Id, this._player1.Name, this._gameServer1.Object.Id).ConfigureAwait(false);
        await this.PlayerEnteredGameAsync(this._player2.Id, this._player2.Name, this._gameServer2.Object.Id).ConfigureAwait(false);
        await this._friendServer.FriendRequestAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);

        await this._friendServer.FriendResponseAsync(this._player2.Name, this._player1.Name, false).ConfigureAwait(false);
        this._gameServer1.Verify(g => g.FriendOnlineStateChangedAsync(this._player1.Name, this._player2.Name, this._gameServer2.Object.Id), Times.Never);
        this._gameServer2.Verify(g => g.FriendOnlineStateChangedAsync(this._player2.Name, this._player1.Name, this._gameServer1.Object.Id), Times.Never);

        var context = this._persistenceContextProvider.CreateNewFriendServerContext();
        var friendItem = (await context.GetFriendsAsync(this._player1.Id).ConfigureAwait(false)).FirstOrDefault();
        Assert.That(friendItem, Is.Not.Null);
        Assert.That(friendItem!.CharacterName, Is.EqualTo(this._player1.Name));
        Assert.That(friendItem.FriendName, Is.EqualTo(this._player2.Name));
        Assert.That(friendItem.RequestOpen, Is.False);
        Assert.That(friendItem.Accepted, Is.False);
    }

    /// <summary>
    /// Tests that a friend response without a corresponding request does not create friend list entries.
    /// </summary>
    [Test]
    public async ValueTask FriendResponseWithoutRequestAsync()
    {
        await this.PlayerEnteredGameAsync(this._player1.Id, this._player1.Name, this._gameServer1.Object.Id).ConfigureAwait(false);
        await this.PlayerEnteredGameAsync(this._player2.Id, this._player2.Name, this._gameServer2.Object.Id).ConfigureAwait(false);

        await this._friendServer.FriendResponseAsync(this._player2.Name, this._player1.Name, true).ConfigureAwait(false);

        this._gameServer1.Verify(g => g.FriendOnlineStateChangedAsync(this._player1.Name, this._player2.Name, this._gameServer2.Object.Id), Times.Never);
        this._gameServer2.Verify(g => g.FriendOnlineStateChangedAsync(this._player2.Name, this._player1.Name, this._gameServer1.Object.Id), Times.Never);
    }

    /// <summary>
    /// Tests if a friend can get deleted from the friend list, but the friend still has the player.
    /// </summary>
    [Test]
    public async ValueTask FriendDeleteAsync()
    {
        await this.PlayerEnteredGameAsync(this._player1.Id, this._player1.Name, this._gameServer1.Object.Id).ConfigureAwait(false);
        await this.PlayerEnteredGameAsync(this._player2.Id, this._player2.Name, this._gameServer2.Object.Id).ConfigureAwait(false);
        await this._friendServer.FriendRequestAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);
        await this._friendServer.FriendResponseAsync(this._player2.Name, this._player1.Name, true).ConfigureAwait(false);

        await this._friendServer.DeleteFriendAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);
        this._gameServer2.Verify(g => g.FriendOnlineStateChangedAsync(this._player2.Name, this._player1.Name, FriendServer.FriendServer.OfflineServerId), Times.Once);
    }

    /// <summary>
    /// Here is tested if the notifications between players in the friend list are working properly.
    /// Is is tested with 2 players in 2 different gameservers.
    /// player1 on gameServer1
    /// player2 on gameServer2.
    /// </summary>
    [Test]
    public async ValueTask TestOnlineListAsync()
    {
        await this.PlayerEnteredGameAsync(this._player1.Id, this._player1.Name, this._gameServer1.Object.Id).ConfigureAwait(false);
        await this.PlayerEnteredGameAsync(this._player2.Id, this._player2.Name, this._gameServer2.Object.Id).ConfigureAwait(false);
        await this._friendServer.FriendRequestAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);
        await this._friendServer.FriendResponseAsync(this._player2.Name, this._player1.Name, true).ConfigureAwait(false);
        await this._friendServer.PlayerLeftGameAsync(this._player1.Id, this._player1.Name).ConfigureAwait(false);
        await this._friendServer.PlayerLeftGameAsync(this._player2.Id, this._player2.Name).ConfigureAwait(false);

        this._gameServer1.Invocations.Clear();
        this._gameServer2.Invocations.Clear();

        await this._friendServer.PlayerEnteredGameAsync((byte)this._gameServer1.Object.Id, this._player1.Id, this._player1.Name).ConfigureAwait(false);
        await this._friendServer.PlayerEnteredGameAsync((byte)this._gameServer2.Object.Id, this._player2.Id, this._player2.Name).ConfigureAwait(false);
        this._gameServer1.Verify(gs => gs.FriendOnlineStateChangedAsync(this._player1.Name, this._player2.Name, this._gameServer2.Object.Id), Times.AtLeastOnce);

        await this._friendServer.PlayerLeftGameAsync(this._player1.Id, this._player1.Name).ConfigureAwait(false);
        this._gameServer2.Verify(gs => gs.FriendOnlineStateChangedAsync(this._player2.Name, this._player1.Name, FriendServer.FriendServer.OfflineServerId), Times.AtLeastOnce);
    }

    /// <summary>
    /// Tests that requesting a nonexistent character fails cleanly without creating a Guid.Empty friend row.
    /// </summary>
    [Test]
    public async ValueTask FriendRequestToMissingCharacterDoesNotCreateEmptyGuidRowAsync()
    {
        await this.PlayerEnteredGameAsync(this._player1.Id, this._player1.Name, this._gameServer1.Object.Id).ConfigureAwait(false);

        var added = await this._friendServer.FriendRequestAsync(this._player1.Name, "NonExistentHero").ConfigureAwait(false);
        Assert.That(added, Is.False);

        using var context = this._persistenceContextProvider.CreateNewFriendServerContext();
        var friends = (await context.GetFriendsAsync(this._player1.Id).ConfigureAwait(false)).ToList();
        Assert.That(friends, Is.Empty);
        Assert.ThrowsAsync<InvalidOperationException>(async () =>
            await context.CreateNewFriendAsync(this._player1.Name, "NonExistentHero").ConfigureAwait(false));
    }

    /// <summary>
    /// Tests that logging in with 10 online friends verifies them in one batched call instead of N per-friend lookups.
    /// </summary>
    [Test]
    public async ValueTask PlayerEnteredGameWithTenOnlineFriendsUsesSingleBatchedReadAsync()
    {
        var countingProvider = new CountingFriendPersistenceProvider(this._persistenceContextProvider);
        var notifier = new FriendNotifierToGameServer(new Dictionary<int, IGameServer>
        {
            { this._gameServer1.Object.Id, this._gameServer1.Object },
            { this._gameServer2.Object.Id, this._gameServer2.Object },
        });
        var server = new FriendServer.FriendServer(
            notifier,
            new Mock<IChatServer>().Object,
            countingProvider,
            NullLogger<FriendServer.FriendServer>.Instance);

        var onlineFriends = new Character[10];
        using (var setupContext = this._persistenceContextProvider.CreateNewContext())
        {
            for (var i = 0; i < onlineFriends.Length; i++)
            {
                onlineFriends[i] = setupContext.CreateNew<Character>();
                onlineFriends[i].Name = $"OnlineFriend{i:D2}";
            }
        }

        await server.PlayerEnteredGameAsync((byte)this._gameServer1.Object.Id, this._player1.Id, this._player1.Name).ConfigureAwait(false);
        foreach (var friend in onlineFriends)
        {
            await server.PlayerEnteredGameAsync((byte)this._gameServer2.Object.Id, friend.Id, friend.Name).ConfigureAwait(false);
            await server.FriendRequestAsync(this._player1.Name, friend.Name).ConfigureAwait(false);
            await server.FriendResponseAsync(friend.Name, this._player1.Name, true).ConfigureAwait(false);
        }

        await server.PlayerLeftGameAsync(this._player1.Id, this._player1.Name).ConfigureAwait(false);
        countingProvider.Reset();
        this._gameServer1.Invocations.Clear();

        await server.PlayerEnteredGameAsync((byte)this._gameServer1.Object.Id, this._player1.Id, this._player1.Name).ConfigureAwait(false);

        Assert.That(countingProvider.BatchedAcceptedCalls, Is.EqualTo(1));
        Assert.That(countingProvider.GetFriendByNamesCalls, Is.EqualTo(0));
        foreach (var friend in onlineFriends)
        {
            this._gameServer1.Verify(
                gs => gs.FriendOnlineStateChangedAsync(this._player1.Name, friend.Name, this._gameServer2.Object.Id),
                Times.AtLeastOnce);
        }
    }

    /// <summary>
    /// Tests that DeleteFriendAsync invokes DeleteBothDirectionsAsync once instead of two directional DeleteAsync calls.
    /// </summary>
    [Test]
    public async ValueTask DeleteFriendUsesSingleBidirectionalDeleteCallAsync()
    {
        var countingProvider = new CountingFriendPersistenceProvider(this._persistenceContextProvider);
        var notifier = new FriendNotifierToGameServer(new Dictionary<int, IGameServer>
        {
            { this._gameServer1.Object.Id, this._gameServer1.Object },
            { this._gameServer2.Object.Id, this._gameServer2.Object },
        });
        var server = new FriendServer.FriendServer(
            notifier,
            new Mock<IChatServer>().Object,
            countingProvider,
            NullLogger<FriendServer.FriendServer>.Instance);

        await server.PlayerEnteredGameAsync((byte)this._gameServer1.Object.Id, this._player1.Id, this._player1.Name).ConfigureAwait(false);
        await server.PlayerEnteredGameAsync((byte)this._gameServer2.Object.Id, this._player2.Id, this._player2.Name).ConfigureAwait(false);
        await server.FriendRequestAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);
        await server.FriendResponseAsync(this._player2.Name, this._player1.Name, true).ConfigureAwait(false);

        countingProvider.Reset();
        await server.DeleteFriendAsync(this._player1.Name, this._player2.Name).ConfigureAwait(false);

        Assert.That(countingProvider.BidirectionalDeleteCalls, Is.EqualTo(1));
        Assert.That(countingProvider.SingleDeleteCalls, Is.EqualTo(0));
        using var verifyContext = this._persistenceContextProvider.CreateNewFriendServerContext();
        Assert.That(await verifyContext.GetFriendsAsync(this._player1.Id).ConfigureAwait(false), Is.Empty);
        Assert.That(await verifyContext.GetFriendsAsync(this._player2.Id).ConfigureAwait(false), Is.Empty);
    }

    /// <summary>
    /// Tests that FriendServerInMemoryContext honors cancelled CancellationTokens on all operations.
    /// </summary>
    [Test]
    public void InMemoryContextHonorsCancelledToken()
    {
        using var context = this._persistenceContextProvider.CreateNewFriendServerContext();
        using var cts = new System.Threading.CancellationTokenSource();
        cts.Cancel();

        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await context.CreateNewFriendAsync(this._player1.Name, this._player2.Name, cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await context.GetFriendByNamesAsync(this._player1.Name, this._player2.Name, cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await context.GetFriendsAsync(this._player1.Id, cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await context.GetFriendNamesAsync(this._player1.Id, cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await context.GetAcceptedFriendNamesAsync(this._player1.Id, new[] { this._player2.Name }, cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await context.GetOpenFriendRequesterNamesAsync(this._player1.Id, cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await context.DeleteAsync(this._player1.Name, this._player2.Name, cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await context.DeleteBothDirectionsAsync(this._player1.Name, this._player2.Name, cts.Token).ConfigureAwait(false));
    }

    private sealed class CountingFriendPersistenceProvider(Persistence.IPersistenceContextProvider inner)
        : Persistence.IPersistenceContextProvider
    {
        public int BatchedAcceptedCalls { get; private set; }

        public int GetFriendByNamesCalls { get; private set; }

        public int SingleDeleteCalls { get; private set; }

        public int BidirectionalDeleteCalls { get; private set; }

        public void Reset()
        {
            this.BatchedAcceptedCalls = 0;
            this.GetFriendByNamesCalls = 0;
            this.SingleDeleteCalls = 0;
            this.BidirectionalDeleteCalls = 0;
        }

        public Persistence.IRepositoryProvider RepositoryProvider => inner.RepositoryProvider;

        public Persistence.IContext CreateNewContext() => inner.CreateNewContext();

        public Persistence.IContext CreateNewContext(DataModel.Configuration.GameConfiguration gameConfiguration)
            => inner.CreateNewContext(gameConfiguration);

        public Persistence.IContext CreateNewTradeContext() => inner.CreateNewTradeContext();

        public Persistence.IPlayerContext CreateNewPlayerContext(DataModel.Configuration.GameConfiguration gameConfiguration)
            => inner.CreateNewPlayerContext(gameConfiguration);

        public Persistence.IConfigurationContext CreateNewConfigurationContext() => inner.CreateNewConfigurationContext();

        public Persistence.IFriendServerContext CreateNewFriendServerContext()
            => new CountingFriendContext(inner.CreateNewFriendServerContext(), this);

        public Persistence.IGuildServerContext CreateNewGuildContext() => inner.CreateNewGuildContext();

        public Persistence.IContext CreateNewTypedContext(Type editType, bool useCache, DataModel.Configuration.GameConfiguration? gameConfiguration = null)
            => inner.CreateNewTypedContext(editType, useCache, gameConfiguration);

        private sealed class CountingFriendContext(
            Persistence.IFriendServerContext innerContext,
            CountingFriendPersistenceProvider owner)
            : Persistence.IFriendServerContext
        {
            public bool HasChanges => innerContext.HasChanges;

            public IDisposable SuspendChangeNotifications() => innerContext.SuspendChangeNotifications();

            public ValueTask<bool> SaveChangesAsync(System.Threading.CancellationToken cancellationToken = default)
                => innerContext.SaveChangesAsync(cancellationToken);

            public bool Detach(object item) => innerContext.Detach(item);

            public void Attach(object item) => innerContext.Attach(item);

            public T CreateNew<T>(params object?[] args)
                where T : class => innerContext.CreateNew<T>(args);

            public object CreateNew(Type type, params object?[] args) => innerContext.CreateNew(type, args);

            public ValueTask<bool> DeleteAsync<T>(T obj, System.Threading.CancellationToken cancellationToken = default)
                where T : class => innerContext.DeleteAsync(obj, cancellationToken);

            public Task<T?> GetByIdAsync<T>(Guid id, System.Threading.CancellationToken cancellationToken = default)
                where T : class => innerContext.GetByIdAsync<T>(id, cancellationToken);

            public Task<object?> GetByIdAsync(Guid id, Type type, System.Threading.CancellationToken cancellationToken = default)
                => innerContext.GetByIdAsync(id, type, cancellationToken);

            public ValueTask<IEnumerable<T>> GetAsync<T>(System.Threading.CancellationToken cancellationToken = default)
                where T : class => innerContext.GetAsync<T>(cancellationToken);

            public ValueTask<System.Collections.IEnumerable> GetAsync(Type type, System.Threading.CancellationToken cancellationToken = default)
                => innerContext.GetAsync(type, cancellationToken);

            public bool IsSupporting(Type type) => innerContext.IsSupporting(type);

            public ValueTask<Friend> CreateNewFriendAsync(
                string characterName,
                string friendName,
                System.Threading.CancellationToken cancellationToken = default)
                => innerContext.CreateNewFriendAsync(characterName, friendName, cancellationToken);

            public ValueTask<Friend?> GetFriendByNamesAsync(
                string characterName,
                string friendName,
                System.Threading.CancellationToken cancellationToken = default)
            {
                owner.GetFriendByNamesCalls++;
                return innerContext.GetFriendByNamesAsync(characterName, friendName, cancellationToken);
            }

            public ValueTask<IEnumerable<FriendViewItem>> GetFriendsAsync(
                Guid characterId,
                System.Threading.CancellationToken cancellationToken = default)
                => innerContext.GetFriendsAsync(characterId, cancellationToken);

            public ValueTask<IEnumerable<string>> GetFriendNamesAsync(
                Guid characterId,
                System.Threading.CancellationToken cancellationToken = default)
                => innerContext.GetFriendNamesAsync(characterId, cancellationToken);

            public ValueTask<IReadOnlyList<string>> GetAcceptedFriendNamesAsync(
                Guid characterId,
                IReadOnlyCollection<string> friendNames,
                System.Threading.CancellationToken cancellationToken = default)
            {
                owner.BatchedAcceptedCalls++;
                return innerContext.GetAcceptedFriendNamesAsync(characterId, friendNames, cancellationToken);
            }

            public ValueTask DeleteAsync(
                string characterName,
                string friendName,
                System.Threading.CancellationToken cancellationToken = default)
            {
                owner.SingleDeleteCalls++;
                return innerContext.DeleteAsync(characterName, friendName, cancellationToken);
            }

            public ValueTask<int> DeleteBothDirectionsAsync(
                string characterName,
                string friendName,
                System.Threading.CancellationToken cancellationToken = default)
            {
                owner.BidirectionalDeleteCalls++;
                return innerContext.DeleteBothDirectionsAsync(characterName, friendName, cancellationToken);
            }

            public ValueTask<IEnumerable<string>> GetOpenFriendRequesterNamesAsync(
                Guid characterId,
                System.Threading.CancellationToken cancellationToken = default)
                => innerContext.GetOpenFriendRequesterNamesAsync(characterId, cancellationToken);

            public void Dispose() => innerContext.Dispose();
        }
    }

    private async ValueTask PlayerEnteredGameAsync(Guid playerId, string playerName, int serverId)
    {
        await this._friendServer.PlayerEnteredGameAsync((byte)serverId, playerId, playerName).ConfigureAwait(false);
    }

    private async ValueTask CheckFriendItemsAfterRequestAsync()
    {
        var context = this._persistenceContextProvider.CreateNewFriendServerContext();
        var friendItem = (await context.GetFriendsAsync(this._player1.Id).ConfigureAwait(false)).FirstOrDefault();
        Assert.That(friendItem, Is.Not.Null);
        Assert.That(friendItem!.CharacterName, Is.EqualTo(this._player1.Name));
        Assert.That(friendItem.FriendName, Is.EqualTo(this._player2.Name));
        Assert.That(friendItem.RequestOpen, Is.True);
        Assert.That(friendItem.Accepted, Is.False);
    }
}