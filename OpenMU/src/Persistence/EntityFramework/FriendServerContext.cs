// <copyright file="FriendServerContext.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework;

using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Logging;

using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.EntityFramework.Model;

/// <summary>
/// A context which is used by the <see cref="IFriendServer"/>.
/// </summary>
internal class FriendServerContext : CachingEntityFrameworkContext, IFriendServerContext
{
    /// <summary>
    /// Initializes a new instance of the <see cref="FriendServerContext" /> class.
    /// </summary>
    /// <param name="context">The context.</param>
    /// <param name="repositoryProvider">The repositoryManager.</param>
    /// <param name="logger">The logger.</param>
    public FriendServerContext(FriendContext context, IContextAwareRepositoryProvider repositoryProvider,
        ILogger<FriendServerContext> logger)
        : base(context, repositoryProvider, null, logger)
    {
    }

    /// <inheritdoc/>
    public async ValueTask<Interfaces.Friend> CreateNewFriendAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default)
    {
        if (string.IsNullOrWhiteSpace(characterName))
        {
            throw new ArgumentException("Character name must not be empty.", nameof(characterName));
        }

        if (string.IsNullOrWhiteSpace(friendName))
        {
            throw new ArgumentException("Friend name must not be empty.", nameof(friendName));
        }

        using var l = await this.Lock.LockAsync(cancellationToken).ConfigureAwait(false);
        var names = new[] { characterName, friendName };
        var matches = await this.Context.Set<CharacterName>()
            .AsNoTracking()
            .Where(character => names.Contains(character.Name))
            .Select(character => new CharacterIdMatch(character.Name, (Guid?)character.Id))
            .ToListAsync(cancellationToken)
            .ConfigureAwait(false);

        var (characterId, friendId) = ResolveCharacterIds(matches, characterName, friendName);
        if (characterId is null || characterId == Guid.Empty)
        {
            throw new InvalidOperationException($"Character '{characterName}' was not found.");
        }

        if (friendId is null || friendId == Guid.Empty)
        {
            throw new InvalidOperationException($"Friend character '{friendName}' was not found.");
        }

        // Construct and track directly under the already-held Lock; calling this.CreateNew<T>()
        // would re-acquire the non-reentrant AsyncLock and deadlock.
        var item = typeof(CachingEntityFrameworkContext).Assembly.CreateNew<Model.Friend>();
        item.CharacterId = characterId.Value;
        item.FriendId = friendId.Value;
        this.Context.Add(item);

        return item;
    }

    /// <inheritdoc/>
    public async ValueTask DeleteAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default)
    {
        using var l = await this.Lock.LockAsync(cancellationToken).ConfigureAwait(false);
        await this.FindItems(characterName, friendName)
            .ExecuteDeleteAsync(cancellationToken)
            .ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask<int> DeleteBothDirectionsAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default)
    {
        using var l = await this.Lock.LockAsync(cancellationToken).ConfigureAwait(false);
        return await this.FindBidirectionalItems(characterName, friendName)
            .ExecuteDeleteAsync(cancellationToken)
            .ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask<Interfaces.Friend?> GetFriendByNamesAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default)
    {
        using var l = await this.Lock.LockAsync(cancellationToken).ConfigureAwait(false);
        return await this.FindItems(characterName, friendName)
            .FirstOrDefaultAsync(cancellationToken)
            .ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask<IEnumerable<FriendViewItem>> GetFriendsAsync(
        Guid characterId,
        CancellationToken cancellationToken = default)
    {
        using var l = await this.Lock.LockAsync(cancellationToken).ConfigureAwait(false);
        return await (from friend in this.Context.Set<Model.Friend>().AsNoTracking()
                      join friendCharacter in this.Context.Set<CharacterName>().AsNoTracking()
                          on friend.FriendId equals friendCharacter.Id
                      join character in this.Context.Set<CharacterName>().AsNoTracking()
                          on friend.CharacterId equals character.Id
                      // SECURITY: restrict to the requesting character's own rows;
                      // without this predicate every player received the whole
                      // server's friend list.
                      where friend.CharacterId == characterId
                      select new FriendViewItem(character.Name, friendCharacter.Name)
                      {
                          Id = friend.Id,
                          CharacterId = friend.CharacterId,
                          FriendId = friend.FriendId,
                          Accepted = friend.Accepted,
                          RequestOpen = friend.RequestOpen,
                      })
            .ToListAsync(cancellationToken)
            .ConfigureAwait(false);
    }

    /// <inheritdoc />
    public async ValueTask<IEnumerable<string>> GetFriendNamesAsync(
        Guid characterId,
        CancellationToken cancellationToken = default)
    {
        using var l = await this.Lock.LockAsync(cancellationToken).ConfigureAwait(false);
        return await (from friend in this.Context.Set<Model.Friend>().AsNoTracking()
                      where friend.CharacterId == characterId
                      join friendCharacter in this.Context.Set<CharacterName>().AsNoTracking()
                          on friend.FriendId equals friendCharacter.Id
                      select friendCharacter.Name)
            .ToListAsync(cancellationToken)
            .ConfigureAwait(false);
    }

    /// <inheritdoc />
    public async ValueTask<IReadOnlyList<string>> GetAcceptedFriendNamesAsync(
        Guid characterId,
        IReadOnlyCollection<string> friendNames,
        CancellationToken cancellationToken = default)
    {
        if (friendNames.Count == 0)
        {
            return Array.Empty<string>();
        }

        using var l = await this.Lock.LockAsync(cancellationToken).ConfigureAwait(false);
        return await (from friend in this.Context.Set<Model.Friend>().AsNoTracking()
                      where friend.CharacterId == characterId && friend.Accepted && !friend.RequestOpen
                      join friendCharacter in this.Context.Set<CharacterName>().AsNoTracking()
                          on friend.FriendId equals friendCharacter.Id
                      where friendNames.Contains(friendCharacter.Name)
                      select friendCharacter.Name)
            .ToListAsync(cancellationToken)
            .ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask<IEnumerable<string>> GetOpenFriendRequesterNamesAsync(
        Guid characterId,
        CancellationToken cancellationToken = default)
    {
        using var l = await this.Lock.LockAsync(cancellationToken).ConfigureAwait(false);
        return await (from friend in this.Context.Set<Model.Friend>().AsNoTracking()
                      where friend.RequestOpen && friend.FriendId == characterId
                      join requester in this.Context.Set<CharacterName>().AsNoTracking()
                          on friend.CharacterId equals requester.Id
                      select requester.Name)
            .ToListAsync(cancellationToken)
            .ConfigureAwait(false);
    }

    private static (Guid? CharacterId, Guid? FriendId) ResolveCharacterIds(
        IReadOnlyList<CharacterIdMatch> matches,
        string characterName,
        string friendName)
    {
        Guid? characterId = null;
        Guid? friendId = null;
        foreach (var match in matches)
        {
            if (match.Name == characterName)
            {
                characterId = match.Id;
            }

            if (match.Name == friendName)
            {
                friendId = match.Id;
            }
        }

        return (characterId, friendId);
    }

    private readonly record struct CharacterIdMatch(string Name, Guid? Id);

    private IQueryable<Model.Friend> FindItems(string characterName, string friendName)
    {
        return from friend in this.Context.Set<Model.Friend>()
               join friendCharacter in this.Context.Set<CharacterName>() on friend.FriendId equals friendCharacter.Id
               join character in this.Context.Set<CharacterName>() on friend.CharacterId equals character.Id
               where friendCharacter.Name == friendName && character.Name == characterName
               select friend;
    }

    private IQueryable<Model.Friend> FindBidirectionalItems(string characterName, string friendName)
    {
        return from friend in this.Context.Set<Model.Friend>()
               join friendCharacter in this.Context.Set<CharacterName>() on friend.FriendId equals friendCharacter.Id
               join character in this.Context.Set<CharacterName>() on friend.CharacterId equals character.Id
               where (character.Name == characterName && friendCharacter.Name == friendName)
                     || (character.Name == friendName && friendCharacter.Name == characterName)
               select friend;
    }
}