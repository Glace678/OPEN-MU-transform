// <copyright file="GuildServerInMemoryContext.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.InMemory;

using System.Threading;
using MUnique.OpenMU.Persistence.BasicModel;

/// <summary>
/// In-memory context implementation for <see cref="IGuildServerContext"/>.
/// </summary>
public class GuildServerInMemoryContext : InMemoryContext, IGuildServerContext
{
    /// <summary>
    /// Initializes a new instance of the <see cref="GuildServerInMemoryContext"/> class.
    /// </summary>
    /// <param name="provider">The manager which holds the memory repositories.</param>
    public GuildServerInMemoryContext(InMemoryRepositoryProvider provider)
        : base(provider)
    {
    }

    /// <inheritdoc/>
    public async ValueTask<bool> GuildWithNameExistsAsync(string name, CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var guilds = await this.Provider.GetRepository<DataModel.Entities.Guild>()
            .GetAllAsync(cancellationToken).ConfigureAwait(false);
        return guilds.Any(g => g.Name == name);
    }

    /// <inheritdoc/>
    public async ValueTask<IReadOnlyDictionary<Guid, string>> GetMemberNamesAsync(
        Guid guildId, CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var members = (await this.Provider.GetRepository<GuildMember>()
                .GetAllAsync(cancellationToken).ConfigureAwait(false))
            .Where(member => member.GuildId == guildId);
        var characters = await this.Provider.GetRepository<Character>()
            .GetAllAsync(cancellationToken).ConfigureAwait(false);
        return members
            .Select(m => (m.Id, Name: characters.FirstOrDefault(c => c.Id == m.Id)?.Name!))
            .Where(m => m.Name is not null)
            .ToDictionary(m => m.Id, m => m.Name);
    }

    /// <inheritdoc/>
    public async ValueTask<IReadOnlyList<DataModel.Entities.Guild>> GetAlliancesAsync(
        Guid guildId, CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        return (await this.Provider.GetRepository<DataModel.Entities.Guild>()
            .GetAllAsync(cancellationToken)
            .ConfigureAwait(false))
            .Where(g => g.AllianceGuild?.GetId() == guildId)
            .ToList();
    }
}