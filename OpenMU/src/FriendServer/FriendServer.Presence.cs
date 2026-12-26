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

        await this.ReconcileOnlineFriendsAsync(characterId, online, candidates).ConfigureAwait(false);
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

    private async ValueTask ReconcileOnlineFriendsAsync(
        Guid characterId,
        OnlineFriend expected,
        string[] candidates)
    {
        var characterName = expected.PlayerName;
        var onlineCandidates = this.FilterOnlineCandidates(characterName, candidates);
        if (onlineCandidates.Count == 0)
        {
            return;
        }

        using var stripes = await this.LockStripesAsync(characterName, onlineCandidates).ConfigureAwait(false);
        if (!this.OnlineFriends.TryGetValue(characterName, out var actual)
            || !ReferenceEquals(expected, actual))
        {
            return;
        }

        var stillOnline = this.FilterOnlineCandidates(characterName, onlineCandidates);
        if (stillOnline.Count == 0)
        {
            return;
        }

        // A delete may have followed the initial list read. Verify all online candidates in one query
        // while holding every involved stripe in ascending stripe-index order.
        using var context = this._persistenceContextProvider.CreateNewFriendServerContext();
        var acceptedFriends = await context.GetAcceptedFriendNamesAsync(characterId, stillOnline)
            .ConfigureAwait(false);
        foreach (var friendName in acceptedFriends)
        {
            this.ConnectOnlineFriends(characterName, friendName);
        }
    }

    private List<string> FilterOnlineCandidates(string characterName, IReadOnlyCollection<string> candidates)
    {
        var result = new List<string>(candidates.Count);
        foreach (var friendName in candidates)
        {
            if (!string.Equals(characterName, friendName, StringComparison.Ordinal)
                && this.OnlineFriends.ContainsKey(friendName))
            {
                result.Add(friendName);
            }
        }

        return result;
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

    private async ValueTask<IDisposable> LockStripesAsync(string characterName, List<string> friendNames)
    {
        var stripes = new int[friendNames.Count + 1];
        stripes[0] = this.GetStripe(characterName);
        for (var i = 0; i < friendNames.Count; i++)
        {
            stripes[i + 1] = this.GetStripe(friendNames[i]);
        }

        Array.Sort(stripes);
        var leases = new List<IDisposable>(stripes.Length);
        try
        {
            var previous = -1;
            foreach (var stripe in stripes)
            {
                if (stripe == previous)
                {
                    continue;
                }

                previous = stripe;
                leases.Add(await this._playerStateLocks[stripe].LockAsync().ConfigureAwait(false));
            }

            return new StripeGroup(leases);
        }
        catch
        {
            for (var i = leases.Count - 1; i >= 0; i--)
            {
                leases[i].Dispose();
            }

            throw;
        }
    }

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

    private sealed class StripeGroup(List<IDisposable> leases) : IDisposable
    {
        public void Dispose()
        {
            for (var i = leases.Count - 1; i >= 0; i--)
            {
                leases[i].Dispose();
            }
        }
    }
}
