// <copyright file="GuildServer.Alliances.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 联盟组建、解散、分组查询及联动更新。
// 入口：CreateAllianceAsync、DisbandAllianceAsync。
// 协作：共享 GuildServer.cs 持有的状态和依赖。
// 保持联盟锁与成员容器锁的原有获取顺序。

namespace MUnique.OpenMU.GuildServer;

using System.Collections.Concurrent;
using System.Collections.Immutable;
using System.Linq;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;
using Guild = MUnique.OpenMU.DataModel.Entities.Guild;
using GuildMember = MUnique.OpenMU.DataModel.Entities.GuildMember;

public partial class GuildServer
{
    /// <inheritdoc />
    public async ValueTask<AllianceCreationResult> CreateAllianceAsync(uint masterGuildId, uint targetGuildId)
    {
        if (!this._guildDictionary.TryGetValue(masterGuildId, out var masterContainer))
        {
            return AllianceCreationResult.MasterGuildNotFound;
        }

        if (!this._guildDictionary.TryGetValue(targetGuildId, out var targetContainer))
        {
            return AllianceCreationResult.TargetGuildNotFound;
        }

        bool isNewAlliance = false;
        using (await this._allianceLock.LockAsync().ConfigureAwait(false))
        using (await LockPairAsync(masterContainer, targetContainer).ConfigureAwait(false))
        {
            if (masterContainer.IsRemoved)
            {
                return AllianceCreationResult.MasterGuildNotFound;
            }

            if (targetContainer.IsRemoved)
            {
                return AllianceCreationResult.TargetGuildNotFound;
            }

            if (targetContainer.Guild.AllianceGuild is not null)
            {
                return AllianceCreationResult.TargetGuildAlreadyInAlliance;
            }

            try
            {
                // Set the master guild as alliance master (self-reference)
                if (masterContainer.Guild.AllianceGuild is null)
                {
                    masterContainer.Guild.AllianceGuild = masterContainer.Guild;
                    await masterContainer.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
                    isNewAlliance = true;
                }

                // In the target guild's context, load the master guild and set the relationship
                var masterGuildInTargetContext = await targetContainer.DatabaseContext
                    .GetByIdAsync<Guild>(masterContainer.Guild.Id).ConfigureAwait(false);
                if (masterGuildInTargetContext is null)
                {
                    return AllianceCreationResult.GuildNotFoundInTargetContext;
                }

                targetContainer.Guild.AllianceGuild = masterGuildInTargetContext;
                await targetContainer.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this._logger.LogError(ex, "Error when creating an alliance.");
                return AllianceCreationResult.Error;
            }
        }

        if (isNewAlliance)
        {
            await this._changePublisher.AllianceCreatedAsync(masterGuildId, masterGuildId).ConfigureAwait(false);
        }

        await this._changePublisher.AllianceCreatedAsync(masterGuildId, targetGuildId).ConfigureAwait(false);
        return AllianceCreationResult.Success;
    }

    /// <inheritdoc />
    public async ValueTask<bool> RemoveAllianceAsync(uint targetGuildId)
    {
        if (!this._guildDictionary.TryGetValue(targetGuildId, out var targetContainer))
        {
            return false;
        }

        if (targetContainer.Guild.AllianceGuild?.Name is not { } allianceMaster)
        {
            return false;
        }

        if (IsAllianceMaster(targetContainer.Guild))
        {
            return await this.DisbandAllianceAsync(targetGuildId).ConfigureAwait(false);
        }

        var masterGuildId = await this.GetGuildIdByNameAsync(allianceMaster).ConfigureAwait(false);

        bool willHaveNoMembers;
        GuildContainer? masterContainer = null;
        try
        {
            using (await this._allianceLock.LockAsync().ConfigureAwait(false))
            {
                // Decide in advance whether the alliance has any other members besides the
                // target (the target is still counted in the current alliance list).
                willHaveNoMembers = (await this.GetAllianceGuildsAsync(masterGuildId).ConfigureAwait(false)).Count <= 2;
                this._guildDictionary.TryGetValue(masterGuildId, out masterContainer);

                using (masterContainer is not null
                           ? await LockPairAsync(targetContainer, masterContainer).ConfigureAwait(false)
                           : await targetContainer.Lock.LockAsync().ConfigureAwait(false))
                {
                    if (targetContainer.IsRemoved || targetContainer.Guild.AllianceGuild is null)
                    {
                        return false;
                    }

                    await ClearGuildAllianceAsync(targetContainer, masterContainer, willHaveNoMembers)
                        .ConfigureAwait(false);

                    await targetContainer.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
                }

                if (willHaveNoMembers && masterContainer is not null)
                {
                    this._fullyLoadedAllianceIds.TryRemove(masterContainer.Guild.Id, out _);
                }
            }

            await this._changePublisher.AllianceDisbandedAsync(masterGuildId, targetGuildId).ConfigureAwait(false);

            if (willHaveNoMembers && masterGuildId != 0)
            {
                await this._changePublisher.AllianceDisbandedAsync(masterGuildId, masterGuildId).ConfigureAwait(false);
            }

            return true;
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error when removing a guild from alliance.");
            return false;
        }
    }

    /// <summary>
    /// Disbands the alliance of the specified master guild, removing all alliance relationships for all members of the alliance.
    /// </summary>
    /// <param name="masterGuildId">The ID of the master guild.</param>
    /// <returns>True if the alliance was disbanded, false otherwise.</returns>
    public async ValueTask<bool> DisbandAllianceAsync(uint masterGuildId)
    {
        if (!this._guildDictionary.TryGetValue(masterGuildId, out var masterContainer))
        {
            return false;
        }

        if (!IsAllianceMaster(masterContainer.Guild))
        {
            return false;
        }

        try
        {
            using (await this._allianceLock.LockAsync().ConfigureAwait(false))
            {
                if (masterContainer.IsRemoved || !IsAllianceMaster(masterContainer.Guild))
                {
                    return false;
                }

                // Clear AllianceGuild for all members in a single SaveChanges on the master's
                // context, so the disband is atomic instead of stopping halfway through the loop.
                var allianceMembers = this._guildDictionary.Values
                    .Where(g => IsInSameAlliance(g.Guild, masterContainer.Guild))
                    .OrderBy(g => g.Id)
                    .ToList();

                var memberLocks = new List<IDisposable>(allianceMembers.Count + 1);
                try
                {
                    foreach (var member in allianceMembers)
                    {
                        memberLocks.Add(await member.Lock.LockAsync().ConfigureAwait(false));
                    }

                    if (!allianceMembers.Contains(masterContainer))
                    {
                        memberLocks.Add(await masterContainer.Lock.LockAsync().ConfigureAwait(false));
                    }

                    if (masterContainer.IsRemoved)
                    {
                        return false;
                    }

                    await ClearAllianceMembersAsync(masterContainer, allianceMembers).ConfigureAwait(false);

                    await masterContainer.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
                }
                finally
                {
                    for (var i = memberLocks.Count - 1; i >= 0; i--)
                    {
                        memberLocks[i].Dispose();
                    }
                }

                this._fullyLoadedAllianceIds.TryRemove(masterContainer.Guild.Id, out _);
            }

            await this._changePublisher.AllianceDisbandedAsync(masterGuildId, masterGuildId).ConfigureAwait(false);
            return true;
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error when disbanding alliance.");
            return false;
        }
    }

    /// <inheritdoc />
    public async ValueTask<IImmutableList<AllianceGuildEntry>> GetAllianceGuildsAsync(uint guildId)
    {
        if (!this._guildDictionary.TryGetValue(guildId, out var guildContainer))
        {
            return ImmutableList<AllianceGuildEntry>.Empty;
        }

        if (guildContainer.Guild.AllianceGuild is null)
        {
            return ImmutableList<AllianceGuildEntry>.Empty;
        }

        var masterGuid = GetAllianceMasterGuid(guildContainer.Guild);
        if (masterGuid == Guid.Empty)
        {
            return ImmutableList<AllianceGuildEntry>.Empty;
        }

        var runtimeGuilds = this._guildDictionary.Values
            .Where(guild => GetAllianceMasterGuid(guild.Guild) == masterGuid)
            .Select(guild => new AllianceGuildEntry(
                guild.Id,
                guild.Guild.Name ?? string.Empty,
                guild.Guild.Members.Count,
                guild.Guild.Logo))
            .ToImmutableList();
        if (this._fullyLoadedAllianceIds.ContainsKey(masterGuid))
        {
            return runtimeGuilds;
        }

        // Loading one alliance guild normally materializes the complete alliance. The database fallback
        // covers a cold or incomplete runtime cache without adding a round-trip to the alliance-chat path.
        using var context = this._persistenceContextProvider.CreateNewGuildContext();
        var persistentGuilds = await context.GetAlliancesAsync(masterGuid).ConfigureAwait(false);
        var result = ImmutableList.CreateBuilder<AllianceGuildEntry>();
        foreach (var persistentGuild in persistentGuilds)
        {
            if (await this.GetOrCreateGuildContainerAsync(persistentGuild.Id).ConfigureAwait(
                false) is not { } runtimeGuild)
            {
                continue;
            }

            result.Add(new(
                runtimeGuild.Id,
                persistentGuild.Name ?? string.Empty,
                persistentGuild.Members.Count,
                persistentGuild.Logo));
        }

        if (result.Count == persistentGuilds.Count)
        {
            this._fullyLoadedAllianceIds.TryAdd(masterGuid, 0);
        }

        return result.ToImmutable();
    }

    /// <inheritdoc />
    public ValueTask<bool> IsAllianceMasterAsync(uint guildId)
    {
        if (!this._guildDictionary.TryGetValue(guildId, out var guildContainer))
        {
            return ValueTask.FromResult(false);
        }

        return ValueTask.FromResult(IsAllianceMaster(guildContainer.Guild));
    }

    private static bool IsAllianceMaster(Guild guild)
    {
        if (guild.AllianceGuild is null)
        {
            return false;
        }

        if (ReferenceEquals(guild.AllianceGuild, guild))
        {
            return true;
        }

        return guild.AllianceGuild is Guild allianceGuild && allianceGuild.Id == guild.Id;
    }

    private static Guid GetAllianceMasterGuid(Guild guild)
    {
        if (guild.AllianceGuild is not Guild masterGuild)
        {
            return Guid.Empty;
        }

        return masterGuild.Id;
    }

    private static bool IsInSameAlliance(Guild guild, Guild masterGuild)
    {
        if (guild.AllianceGuild is null)
        {
            return false;
        }

        var masterGuid = GetAllianceMasterGuid(masterGuild);
        if (masterGuid == Guid.Empty)
        {
            // masterGuild must itself be the master - compare by reference or ID
            return (guild.AllianceGuild is Guild allianceGuildOfMember
                    && allianceGuildOfMember.Id == masterGuild.Id)
                   || ReferenceEquals(guild.AllianceGuild, masterGuild);
        }

        return GetAllianceMasterGuid(guild) == masterGuid;
    }

    /// <summary>
    /// Gets the runtime uint IDs of all guilds in the alliance of the given guild.
    /// If the guild is not in an alliance, returns a list containing only the guild's own ID.
    /// </summary>
    /// <remarks>
    /// Note: this iterates all entries in <see cref="_guildDictionary"/> to find alliance members.
    /// For the expected number of online guilds this is acceptable; a separate alliance-to-members index
    /// could be introduced in the future if profiling shows this to be a bottleneck.
    /// </remarks>
    private IReadOnlyList<uint> GetAllianceMemberIds(uint guildId)
    {
        if (!this._guildDictionary.TryGetValue(guildId, out var guildContainer))
        {
            return [guildId];
        }

        var masterGuid = GetAllianceMasterGuid(guildContainer.Guild);
        if (masterGuid == Guid.Empty)
        {
            return [guildId];
        }

        return this._guildDictionary
            .Where(kvp => GetAllianceMasterGuid(kvp.Value.Guild) == masterGuid)
            .Select(kvp => kvp.Key)
            .ToList();
    }

    private static async ValueTask ClearGuildAllianceAsync(
        GuildContainer targetContainer, GuildContainer? masterContainer, bool willHaveNoMembers)
    {
        targetContainer.Guild.AllianceGuild = null;
        if (!willHaveNoMembers || masterContainer is not { IsRemoved: false })
        {
            return;
        }

        // Write both sides in the same persistence context for the following atomic SaveChanges.
        var masterInTargetContext = await targetContainer.DatabaseContext
            .GetByIdAsync<Guild>(masterContainer.Guild.Id).ConfigureAwait(false);
        if (masterInTargetContext is not null)
        {
            masterInTargetContext.AllianceGuild = null;
        }

        masterContainer.Guild.AllianceGuild = null;
    }

    private static async ValueTask ClearAllianceMembersAsync(
        GuildContainer masterContainer, IReadOnlyList<GuildContainer> allianceMembers)
    {
        foreach (var member in allianceMembers)
        {
            member.Guild.AllianceGuild = null;
            if (member == masterContainer)
            {
                continue;
            }

            var memberInMasterContext = await masterContainer.DatabaseContext
                .GetByIdAsync<Guild>(member.Guild.Id).ConfigureAwait(false);
            if (memberInMasterContext is not null)
            {
                memberInMasterContext.AllianceGuild = null;
            }
        }
    }
}
