// <copyright file="IGuildServerContext.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence;

using System.Threading;
using MUnique.OpenMU.Interfaces;

/// <summary>
/// A context which is used by the <see cref="IGuildServer"/>.
/// </summary>
public interface IGuildServerContext : IContext
{
    /// <summary>
    /// Returns if the guild with the specified name exists.
    /// </summary>
    /// <param name="name">The name.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>True, if the guild with the specified name exists.</returns>
    ValueTask<bool> GuildWithNameExistsAsync(string name, CancellationToken cancellationToken = default);

    /// <summary>
    /// Gets the member names of a guild.
    /// </summary>
    /// <param name="guildId">The guild identifier.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The member names of a guild.</returns>
    /// <remarks>Since names are stored in Character.Name and not duplicated.</remarks>
    ValueTask<IReadOnlyDictionary<Guid, string>> GetMemberNamesAsync(
        Guid guildId,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Gets the alliances of a guild.
    /// </summary>
    /// <param name="guildId">The guild identifier.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The ids of the alliances of a guild.</returns>
    ValueTask<IReadOnlyList<DataModel.Entities.Guild>> GetAlliancesAsync(
        Guid guildId,
        CancellationToken cancellationToken = default);
}