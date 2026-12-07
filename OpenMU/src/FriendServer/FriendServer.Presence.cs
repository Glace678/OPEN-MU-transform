// <copyright file="FriendServer.Presence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Reconcile online observers with the saved friendship graph.
// Entry points: Character enter, leave and visibility changes.
// Collaborators: Friend persistence, online observer notifications, and stripe locks.
// Invariant: Pair mutations hold both stripes in stable stripe-index order.

namespace MUnique.OpenMU.FriendServer;

using System.Collections.Immutable;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Interfaces;

/// <content>
/// Contains the coordinated friend operations of the server.
/// </content>
public partial class FriendServer
{
    /// <inheritdoc/>
    public async ValueTask PlayerEnteredGameAsync(byte serverId, Guid characterId, string characterName)
    {
        OnlineFriend online;
        string[] candidates;
        using (await this.LockPlayerAsync(characterName).ConfigureAwait(false))
        using (var context = this._persistenceContextProvider.CreateNewFriendServerContext())
        {
            var friends = (await context.GetFriendNamesAsync(characterId).ConfigureAwait(false)).ToImmutableList();
            var requesters = await context.GetOpenFriendRequesterNamesAsync(characterId).ConfigureAwait(false);
            var initialization = new MessengerInitializationData(characterName, friends, requesters.ToImmutableList());
            await this.NotifyMessengerInitializedAsync(serverId, initialization).ConfigureAwait(false);
            online = this.GetOrAddOnlineFriend(characterName, serverId);
            online.ChangeServer(serverId);
            candidates = friends.ToArray();
        }

        foreach (var friendName in candidates)
        {
            await this.ReconcileOnlinePairAsync(online, friendName).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public async ValueTask PlayerLeftGameAsync(Guid characterId, string characterName)
    {
        using var state = await this.LockPlayerAsync(characterName).ConfigureAwait(false);
        if (this.OnlineFriends.TryRemove(characterName, out var oldObserver))
        {
            oldObserver.ChangeServer(OfflineServerId);
            oldObserver.OnCompleted();
        }
    }

    /// <inheritdoc/>
    public async ValueTask SetPlayerVisibilityStateAsync(
        byte serverId, Guid characterId, string characterName, bool isVisible)
    {
        using (await this.LockPlayerAsync(characterName).ConfigureAwait(false))
        {
            if (this.OnlineFriends.TryGetValue(characterName, out var observer))
            {
                observer.ChangeServer(isVisible ? serverId : InvisibleServerId);
                return;
            }
        }

        if (isVisible)
        {
            await this.PlayerEnteredGameAsync(serverId, characterId, characterName).ConfigureAwait(false);
        }
    }

    private OnlineFriend GetOrAddOnlineFriend(string characterName, int serverId)
    {
        if (this.OnlineFriends.TryGetValue(characterName, out var current))
        {
            return current;
        }

        var observer = new OnlineFriend(this._friendNotifier, characterName) { ServerId = serverId };
        this.OnlineFriends[characterName] = observer;
        return observer;
    }

    private async ValueTask NotifyMessengerInitializedAsync(byte serverId, MessengerInitializationData initialization)
    {
        try
        {
            await this._friendNotifier.InitializeMessengerAsync(serverId, initialization).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Unexpected error when initializing messenger on server {ServerId}.", serverId);
        }
    }

    private async ValueTask ReconcileOnlinePairAsync(OnlineFriend expected, string friendName)
    {
        var characterName = expected.PlayerName;
        if (string.Equals(characterName, friendName, StringComparison.Ordinal))
        {
            return;
        }

        using var pair = await this.LockFriendPairAsync(characterName, friendName).ConfigureAwait(false);
        if (!this.OnlineFriends.TryGetValue(characterName, out var actual)
            || !ReferenceEquals(expected, actual) || !this.OnlineFriends.ContainsKey(friendName))
        {
            return;
        }

        // A delete may have followed the initial list read. Never reconnect from that stale snapshot.
        using var context = this._persistenceContextProvider.CreateNewFriendServerContext();
        var friendship = await context.GetFriendByNamesAsync(characterName, friendName).ConfigureAwait(false);
        if (friendship is { Accepted: true, RequestOpen: false })
        {
            this.ConnectOnlineFriends(characterName, friendName);
        }
    }

    private void ConnectOnlineFriends(string firstName, string secondName)
    {
        if (!this.OnlineFriends.TryGetValue(firstName, out var first)
            || !this.OnlineFriends.TryGetValue(secondName, out var second)
            || ReferenceEquals(first, second))
        {
            return;
        }

        if (!first.HasSubscriber(second))
        {
            second.AddSubscription(first.Subscribe(second));
            second.OnNext(first);
        }

        if (!second.HasSubscriber(first))
        {
            first.AddSubscription(second.Subscribe(first));
            first.OnNext(second);
        }
    }

    private int GetStripe(string name)
        => (StringComparer.Ordinal.GetHashCode(name) & int.MaxValue) % this._playerStateLocks.Length;

    private async ValueTask<IDisposable> LockPlayerAsync(string name)
        => await this._playerStateLocks[this.GetStripe(name)].LockAsync().ConfigureAwait(false);

    private async ValueTask<IDisposable> LockFriendPairAsync(string firstName, string secondName)
    {
        var first = this.GetStripe(firstName);
        var second = this.GetStripe(secondName);

        // Name ordering alone can reverse two physical locks when four names collide into two stripes.
        var firstLease = await this._playerStateLocks[Math.Min(first, second)].LockAsync().ConfigureAwait(false);
        if (first == second)
        {
            return firstLease;
        }

        try
        {
            var secondLease = await this._playerStateLocks[Math.Max(first, second)].LockAsync().ConfigureAwait(false);
            return new StripePair(firstLease, secondLease);
        }
        catch
        {
            firstLease.Dispose();
            throw;
        }
    }

    private sealed class StripePair(IDisposable lower, IDisposable higher) : IDisposable
    {
        public void Dispose()
        {
            higher.Dispose();
            lower.Dispose();
        }
    }
}
