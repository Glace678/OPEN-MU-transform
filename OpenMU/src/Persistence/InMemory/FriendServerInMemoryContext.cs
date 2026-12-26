// <copyright file="FriendServerInMemoryContext.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.InMemory;

using System.Threading;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.BasicModel;
using Friend = MUnique.OpenMU.Interfaces.Friend;

/// <summary>
/// In-memory context implementation for <see cref="IFriendServerContext"/>.
/// </summary>
public class FriendServerInMemoryContext : InMemoryContext, IFriendServerContext
{
    /// <summary>
    /// Initializes a new instance of the <see cref="FriendServerInMemoryContext"/> class.
    /// </summary>
    /// <param name="provider">The manager which holds the memory repositories.</param>
    public FriendServerInMemoryContext(InMemoryRepositoryProvider provider)
        : base(provider)
    {
    }

    /// <inheritdoc/>
    public async ValueTask<Friend> CreateNewFriendAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (string.IsNullOrWhiteSpace(characterName))
        {
            throw new ArgumentException("Character name must not be empty.", nameof(characterName));
        }

        if (string.IsNullOrWhiteSpace(friendName))
        {
            throw new ArgumentException("Friend name must not be empty.", nameof(friendName));
        }

        var characters = (await this.Provider.GetRepository<Character>().GetAllAsync(cancellationToken)
            .ConfigureAwait(false)).ToList();
        var characterId = characters.FirstOrDefault(character => character.Name == characterName)?.Id;
        var friendId = characters.FirstOrDefault(character => character.Name == friendName)?.Id;
        if (characterId is null || characterId == Guid.Empty)
        {
            throw new InvalidOperationException($"Character '{characterName}' was not found.");
        }

        if (friendId is null || friendId == Guid.Empty)
        {
            throw new InvalidOperationException($"Friend character '{friendName}' was not found.");
        }

        var friend = this.CreateNew<MUnique.OpenMU.Interfaces.Friend>();
        friend.CharacterId = characterId.Value;
        friend.FriendId = friendId.Value;
        return friend;
    }

    /// <inheritdoc/>
    public async ValueTask<Friend?> GetFriendByNamesAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var characters = (await this.Provider.GetRepository<Character>().GetAllAsync(cancellationToken)
            .ConfigureAwait(false)).ToList();
        var friendId = characters.FirstOrDefault(character => character.Name == friendName)?.Id;
        var characterId = characters.FirstOrDefault(character => character.Name == characterName)?.Id;
        if (friendId is null || characterId is null)
        {
            return null;
        }

        return (await this.Provider.GetRepository<Friend>().GetAllAsync(cancellationToken)
            .ConfigureAwait(false)).FirstOrDefault(f => f.FriendId == friendId && f.CharacterId == characterId);
    }

    /// <inheritdoc/>
    public async ValueTask<IEnumerable<FriendViewItem>> GetFriendsAsync(
        Guid characterId,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var characters = await this.Provider.GetRepository<Character>().GetAllAsync(cancellationToken)
            .ConfigureAwait(false);
        return (await this.Provider.GetRepository<Friend>().GetAllAsync(cancellationToken)
                .ConfigureAwait(false))
            .Where(f => f.CharacterId == characterId)
            .Select(f => (Friend: f, CharacterName: characters.FirstOrDefault(c => c.Id == f.CharacterId)?.Name,
                FriendName: characters.FirstOrDefault(c => c.Id == f.FriendId)?.Name))
            .Where(f => f.CharacterName is not null && f.FriendName is not null)
            .Select(f => new FriendViewItem(f.CharacterName!, f.FriendName!)
            {
                Accepted = f.Friend.Accepted,
                CharacterId = f.Friend.CharacterId,
                FriendId = f.Friend.FriendId,
                Id = f.Friend.Id,
                RequestOpen = f.Friend.RequestOpen,
            });
    }

    /// <inheritdoc />
    public async ValueTask<IEnumerable<string>> GetFriendNamesAsync(
        Guid characterId,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var characters = await this.Provider.GetRepository<Character>().GetAllAsync(cancellationToken)
            .ConfigureAwait(false);
        return (await this.Provider.GetRepository<Friend>().GetAllAsync(cancellationToken)
                .ConfigureAwait(false))
            .Where(f => f.CharacterId == characterId)
            .Select(f => characters.FirstOrDefault(c => c.Id == f.FriendId)?.Name!)
            .Where(name => name is not null);
    }

    /// <inheritdoc />
    public async ValueTask<IReadOnlyList<string>> GetAcceptedFriendNamesAsync(
        Guid characterId,
        IReadOnlyCollection<string> friendNames,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (friendNames.Count == 0)
        {
            return Array.Empty<string>();
        }

        var candidateSet = new HashSet<string>(friendNames, StringComparer.Ordinal);
        var characters = await this.Provider.GetRepository<Character>().GetAllAsync(cancellationToken)
            .ConfigureAwait(false);
        return (await this.Provider.GetRepository<Friend>().GetAllAsync(cancellationToken)
                .ConfigureAwait(false))
            .Where(f => f.CharacterId == characterId && f.Accepted && !f.RequestOpen)
            .Select(f => characters.FirstOrDefault(c => c.Id == f.FriendId)?.Name)
            .Where(name => name is not null && candidateSet.Contains(name))
            .Cast<string>()
            .ToList();
    }

    /// <inheritdoc/>
    public async ValueTask DeleteAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (await this.GetFriendByNamesAsync(characterName, friendName, cancellationToken)
                .ConfigureAwait(false) is { } item)
        {
            await this.DeleteAsync(item).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public async ValueTask<int> DeleteBothDirectionsAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var characters = (await this.Provider.GetRepository<Character>().GetAllAsync(cancellationToken)
            .ConfigureAwait(false)).ToList();
        var characterId = characters.FirstOrDefault(character => character.Name == characterName)?.Id;
        var friendId = characters.FirstOrDefault(character => character.Name == friendName)?.Id;
        if (characterId is null || friendId is null)
        {
            return 0;
        }

        var items = (await this.Provider.GetRepository<Friend>().GetAllAsync(cancellationToken)
                .ConfigureAwait(false))
            .Where(f => (f.CharacterId == characterId && f.FriendId == friendId)
                        || (f.CharacterId == friendId && f.FriendId == characterId))
            .ToList();
        foreach (var item in items)
        {
            await this.DeleteAsync(item).ConfigureAwait(false);
        }

        return items.Count;
    }

    /// <inheritdoc/>
    public async ValueTask<IEnumerable<string>> GetOpenFriendRequesterNamesAsync(
        Guid characterId,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var characters = await this.Provider.GetRepository<Character>().GetAllAsync(cancellationToken)
            .ConfigureAwait(false);
        return (await this.Provider.GetRepository<Friend>().GetAllAsync(cancellationToken)
                .ConfigureAwait(false))
            .Where(f => f.FriendId == characterId && f.RequestOpen)
            .Select(f => characters.FirstOrDefault(c => c.Id == f.CharacterId)?.Name!)
            .Where(name => name is not null);
    }
}