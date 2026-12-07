// <copyright file="GuildServer.AlliancePersistence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Persist complete alliance changes with one database context.
// Entry points: Create, leave, and disband alliance.
// Collaborators: Ordered guild locks, guild contexts and the runtime alliance index.
// Invariant: A rejected save cannot publish or leave a partial runtime membership.

namespace MUnique.OpenMU.GuildServer;

using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using Guild = MUnique.OpenMU.DataModel.Entities.Guild;

/// <content>
/// Contains the coordinated guild operations of the server.
/// </content>
public partial class GuildServer
{
    private static async ValueTask<AllianceCreationResult> PersistNewAllianceAsync(
        GuildContainer master, GuildContainer target)
    {
        var persistedTarget = await master.DatabaseContext.GetByIdAsync<Guild>(target.Guild.Id).ConfigureAwait(false);
        var masterInTarget = await target.DatabaseContext.GetByIdAsync<Guild>(master.Guild.Id).ConfigureAwait(false);
        if (persistedTarget is null || masterInTarget is null)
        {
            return AllianceCreationResult.GuildNotFoundInTargetContext;
        }

        AllianceEdit[] edits = [new(master.Guild, master.Guild), new(persistedTarget, master.Guild)];
        if (!await CommitAllianceEditsAsync(master.DatabaseContext, edits).ConfigureAwait(false))
        {
            return AllianceCreationResult.Error;
        }

        target.Guild.AllianceGuild = masterInTarget;
        return AllianceCreationResult.Success;
    }

    private static async ValueTask<bool> ClearGuildAllianceAsync(
        GuildContainer target, GuildContainer? master, bool leavingLastMember)
    {
        var context = target.DatabaseContext;
        if (!leavingLastMember || master is not { IsRemoved: false })
        {
            return await CommitAllianceEditsAsync(context, [new(target.Guild, null)]).ConfigureAwait(false);
        }

        var masterInContext = await context.GetByIdAsync<Guild>(master.Guild.Id).ConfigureAwait(false);
        if (masterInContext is null)
        {
            return false;
        }

        if (!await CommitAllianceEditsAsync(context, [new(target.Guild, null), new(masterInContext, null)])
            .ConfigureAwait(false))
        {
            return false;
        }

        master.Guild.AllianceGuild = null;
        return true;
    }

    private static async ValueTask<bool> ClearAllianceMembersAsync(
        GuildContainer master, IReadOnlyList<GuildContainer> allianceMembers)
    {
        var context = master.DatabaseContext;
        var edits = new List<AllianceEdit>(allianceMembers.Count);
        foreach (var member in allianceMembers)
        {
            var stored = ReferenceEquals(master, member)
                ? master.Guild
                : await context.GetByIdAsync<Guild>(member.Guild.Id).ConfigureAwait(false);
            if (stored is null)
            {
                return false;
            }

            edits.Add(new(stored, null));
        }

        if (!await CommitAllianceEditsAsync(context, edits).ConfigureAwait(false))
        {
            return false;
        }

        foreach (var member in allianceMembers)
        {
            member.Guild.AllianceGuild = null;
        }

        return true;
    }

    private static async ValueTask<bool> CommitAllianceEditsAsync(
        IGuildServerContext context, IReadOnlyList<AllianceEdit> edits)
    {
        var saved = false;
        try
        {
            foreach (var edit in edits)
            {
                edit.Apply();
            }

            saved = await context.SaveChangesAsync().ConfigureAwait(false);
            return saved;
        }
        finally
        {
            if (!saved)
            {
                foreach (var edit in edits)
                {
                    edit.Restore();
                }
            }
        }
    }

    private sealed class AllianceEdit(Guild guild, Interfaces.Guild? next)
    {
        private readonly Interfaces.Guild? _previous = guild.AllianceGuild;

        public void Apply() => guild.AllianceGuild = next;

        public void Restore() => guild.AllianceGuild = this._previous;
    }
}
