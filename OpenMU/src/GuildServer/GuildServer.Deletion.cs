// <copyright file="GuildServer.Deletion.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Remove guilds and their incoming hostility references.
// Entry points: Guild deletion and ordered guild-container acquisition.
// Collaborators: The alliance lock, guild persistence and cached guild containers.
// Invariant: Relationship writers take the alliance lock before guild containers in increasing ID order.

namespace MUnique.OpenMU.GuildServer;

using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Persistence;
using Guild = MUnique.OpenMU.DataModel.Entities.Guild;

/// <content>
/// Contains the coordinated guild operations of the server.
/// </content>
public partial class GuildServer
{
    private enum DeleteOutcome
    {
        NoChange,
        StillAllied,
        Removed,
    }

    private static async ValueTask<bool> RemoveGuildFromDatabaseAsync(GuildContainer target)
    {
        var context = target.DatabaseContext;
        var persisted = await context.GetAsync<Guild>().ConfigureAwait(false);
        foreach (var guild in persisted.Where(guild => PointsAt(guild, target.Guild.Id)))
        {
            guild.Hostility = null;
        }

        await context.DeleteAsync(target.Guild).ConfigureAwait(false);
        return await context.SaveChangesAsync().ConfigureAwait(false);
    }

    private static bool PointsAt(Guild guild, Guid destination)
        => guild.Hostility is Guild hostile && hostile.Id == destination;

    private static async ValueTask<IDisposable> LockGuildsAsync(IEnumerable<GuildContainer> containers)
    {
        var lease = new GuildLocks();
        try
        {
            foreach (var container in containers.Distinct().OrderBy(container => container.Id))
            {
                lease.Add(await container.Lock.LockAsync().ConfigureAwait(false));
            }

            return lease;
        }
        catch
        {
            lease.Dispose();
            throw;
        }
    }

    private async ValueTask DeleteGuildAsync(GuildContainer target)
    {
        while (true)
        {
            var outcome = await this.TryDeleteGuildUnderLockAsync(target).ConfigureAwait(false);
            if (outcome == DeleteOutcome.Removed)
            {
                await this._changePublisher.GuildDeletedAsync(target.Id).ConfigureAwait(false);
                return;
            }

            if (outcome == DeleteOutcome.NoChange || !await this.RemoveAllianceAsync(target.Id).ConfigureAwait(false))
            {
                return;
            }
        }
    }

    private async ValueTask<DeleteOutcome> TryDeleteGuildUnderLockAsync(GuildContainer target)
    {
        using var alliance = await this._allianceLock.LockAsync().ConfigureAwait(false);
        if (target.IsRemoved)
        {
            return DeleteOutcome.NoChange;
        }

        if (target.Guild.AllianceGuild is not null)
        {
            return DeleteOutcome.StillAllied;
        }

        var removed = await this.DeleteUnalliedGuildAsync(target).ConfigureAwait(false);
        return removed ? DeleteOutcome.Removed : DeleteOutcome.NoChange;
    }

    private async ValueTask<bool> DeleteUnalliedGuildAsync(GuildContainer target)
    {
        var persistentId = target.Guild.Id;
        var incoming = this._guildDictionary.Values
            .Where(container => PointsAt(container.Guild, persistentId)).Append(target).Distinct().ToArray();
        using var guildLocks = await LockGuildsAsync(incoming).ConfigureAwait(false);
        if (target.IsRemoved)
        {
            return false;
        }

        if (!await RemoveGuildFromDatabaseAsync(target).ConfigureAwait(false))
        {
            this._logger.LogWarning("Could not save deletion of guild {GuildId}.", target.Id);
            return false;
        }

        foreach (var container in incoming)
        {
            if (!container.IsRemoved && PointsAt(container.Guild, persistentId))
            {
                container.Guild.Hostility = null;
            }
        }

        this.RemoveGuildContainer(target);
        return true;
    }

    private sealed class GuildLocks : IDisposable
    {
        private readonly List<IDisposable> _locked = new();

        public void Add(IDisposable lease) => this._locked.Add(lease);

        public void Dispose()
        {
            for (var i = this._locked.Count - 1; i >= 0; i--)
            {
                this._locked[i].Dispose();
            }
        }
    }
}
