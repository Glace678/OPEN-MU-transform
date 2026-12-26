// <copyright file="IFriendServerContext.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence;

using System.Threading;
using MUnique.OpenMU.Interfaces;

/// <summary>
/// A context which is used by the <see cref="T:MUnique.OpenMU.Interfaces.IFriendServer" />.
/// </summary>
public interface IFriendServerContext : IContext
{
    /// <summary>
    /// Creates a new friend view item.
    /// </summary>
    /// <param name="characterName">Name of the character.</param>
    /// <param name="friendName">Name of the friend.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The created friend view item.</returns>
    ValueTask<Friend> CreateNewFriendAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Gets the friend view item by friend.
    /// </summary>
    /// <param name="characterName">Name of the character holding the friend view item in its friendlist.</param>
    /// <param name="friendName">Name of the friend.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The friend view item of the friend.</returns>
    ValueTask<Friend?> GetFriendByNamesAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Gets the friends of a character.
    /// </summary>
    /// <param name="characterId">Id of the character.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The friends of the character.</returns>
    ValueTask<IEnumerable<FriendViewItem>> GetFriendsAsync(
        Guid characterId,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Gets the friend names of a character.
    /// </summary>
    /// <param name="characterId">Id of the character.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The friend names of the character.</returns>
    ValueTask<IEnumerable<string>> GetFriendNamesAsync(
        Guid characterId,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Gets the subset of <paramref name="friendNames"/> that have an accepted, non-open friendship
    /// with <paramref name="characterId"/>.
    /// </summary>
    /// <param name="characterId">Id of the character.</param>
    /// <param name="friendNames">Candidate friend names to verify.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The verified accepted friend names.</returns>
    ValueTask<IReadOnlyList<string>> GetAcceptedFriendNamesAsync(
        Guid characterId,
        IReadOnlyCollection<string> friendNames,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Deletes the friend with name <paramref name="friendName"/> from the friendlist of <paramref name="characterName"/>.
    /// </summary>
    /// <param name="characterName">Name of the character holding the friend view item in its friendlist.</param>
    /// <param name="friendName">Name of the friend.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    ValueTask DeleteAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Deletes the friendship between <paramref name="characterName"/> and <paramref name="friendName"/>
    /// in both directions.
    /// </summary>
    /// <param name="characterName">Name of the first character.</param>
    /// <param name="friendName">Name of the second character.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The number of deleted friend rows.</returns>
    ValueTask<int> DeleteBothDirectionsAsync(
        string characterName,
        string friendName,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Gets the names from characters which requested a friendship to the character with the specified id and are not answered yet.
    /// </summary>
    /// <param name="characterId">Id of the character.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The open friend requester names.</returns>
    ValueTask<IEnumerable<string>> GetOpenFriendRequesterNamesAsync(
        Guid characterId,
        CancellationToken cancellationToken = default);
}