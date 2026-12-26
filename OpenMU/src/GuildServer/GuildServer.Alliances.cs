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
                if (ReferenceEquals(masterContainer, targetContainer)
                    || (masterContainer.Guild.AllianceGuild is not null && !IsAllianceMaster(masterContainer.Guild)))
                {
                    return AllianceCreationResult.Failed;
                }

                isNewAlliance = masterContainer.Guild.AllianceGuild is null;
                var result = await PersistNewAllianceAsync(masterContainer, targetContainer).ConfigureAwait(false);
                if (result != AllianceCreationResult.Success)
                {
                    return result;
                }

                this.PublishAllianceMemberships(masterContainer, targetContainer);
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
        try
        {
            var result = await this.RemoveAllianceMemberUnderLockAsync(targetGuildId).ConfigureAwait(false);
            if (result is null)
            {
                return false;
            }

            if (result.TargetIsMaster)
            {
                return await this.DisbandAllianceAsync(targetGuildId).ConfigureAwait(false);
            }

            await this._changePublisher.AllianceDisbandedAsync(result.MasterRuntimeId, targetGuildId)
                .ConfigureAwait(false);
            if (result.Dissolved && result.MasterRuntimeId != 0)
            {
                await this._changePublisher.AllianceDisbandedAsync(result.MasterRuntimeId, result.MasterRuntimeId)
                    .ConfigureAwait(false);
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
                await this.EnsureAllianceLoadedAsync(masterContainer.Guild.Id).ConfigureAwait(false);
                var allianceMembers = this.GetIndexedAlliance(masterContainer.Guild.Id).ToList();
                if (!allianceMembers.Contains(masterContainer))
                {
                    allianceMembers.Add(masterContainer);
                }

                using var membersLock = await LockGuildsAsync(allianceMembers).ConfigureAwait(false);
                if (masterContainer.IsRemoved)
                {
                    return false;
                }

                if (!await ClearAllianceMembersAsync(masterContainer, allianceMembers).ConfigureAwait(false))
                {
                    return false;
                }

                this.PublishAllianceMemberships(allianceMembers.ToArray());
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
        var membership = this._alliances.GetMembership(guildId);
        if (membership.Master == Guid.Empty)
        {
            return ImmutableList<AllianceGuildEntry>.Empty;
        }

        if (!this._fullyLoadedAllianceIds.ContainsKey(membership.Master))
        {
            using var alliance = await this._allianceLock.LockAsync().ConfigureAwait(false);
            await this.EnsureAllianceLoadedAsync(this._alliances.GetMaster(guildId)).ConfigureAwait(false);
            membership = this._alliances.GetMembership(guildId);
        }

        return this.GetIndexedMembers(membership.Members)
            .Select(guild => new AllianceGuildEntry(
                guild.Id, guild.Guild.Name ?? string.Empty, guild.Members.Count, guild.Guild.Logo))
            .ToImmutableList();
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

    private async ValueTask<RemovalResult?> RemoveAllianceMemberUnderLockAsync(uint targetId)
    {
        using var alliance = await this._allianceLock.LockAsync().ConfigureAwait(false);
        var master = this._alliances.GetMaster(targetId);
        if (master == Guid.Empty || !this._guildDictionary.TryGetValue(targetId, out var target))
        {
            return null;
        }

        if (target.Guild.Id == master)
        {
            return new(targetId, TargetIsMaster: true, Dissolved: false);
        }

        await this.EnsureAllianceLoadedAsync(master).ConfigureAwait(false);
        var masterContainer = this.FindGuildContainer(master);
        var dissolved = this._alliances.GetMembers(master).Count <= 2;
        using var guilds = masterContainer is not null
            ? await LockPairAsync(target, masterContainer).ConfigureAwait(false)
            : await target.Lock.LockAsync().ConfigureAwait(false);
        if (target.IsRemoved
            || !await ClearGuildAllianceAsync(target, masterContainer, dissolved).ConfigureAwait(false))
        {
            return null;
        }

        this.PublishAllianceMemberships(target, masterContainer);
        if (dissolved)
        {
            this._fullyLoadedAllianceIds.TryRemove(master, out _);
        }

        return new(masterContainer?.Id ?? 0U, TargetIsMaster: false, Dissolved: dissolved);
    }

    private IReadOnlyList<uint> GetAllianceMemberIds(uint guildId)
    {
        var (master, members) = this._alliances.GetMembership(guildId);
        return master == Guid.Empty ? [guildId] : members.ToImmutableArray();
    }

    private IEnumerable<GuildContainer> GetIndexedAlliance(Guid master)
        => this.GetIndexedMembers(this._alliances.GetMembers(master));

    private IEnumerable<GuildContainer> GetIndexedMembers(IEnumerable<uint> membership)
    {
        foreach (var id in membership)
        {
            if (this._guildDictionary.TryGetValue(id, out var container) && !container.IsRemoved)
            {
                yield return container;
            }
        }
    }

    private void PublishAllianceMemberships(params GuildContainer?[] containers)
    {
        var updates = containers.OfType<GuildContainer>()
            .Select(container => (container.Id, GetAllianceMasterGuid(container.Guild))).ToArray();
        this._alliances.Update(updates);
    }

    private async ValueTask EnsureAllianceLoadedAsync(Guid master)
    {
        if (master == Guid.Empty || this._fullyLoadedAllianceIds.ContainsKey(master))
        {
            return;
        }

        using var creation = await this._createContainerLock.LockAsync().ConfigureAwait(false);
        using var context = this._persistenceContextProvider.CreateNewGuildContext();
        await this.LoadAllianceMembersAsync(master, context).ConfigureAwait(false);
        this._fullyLoadedAllianceIds.TryAdd(master, 0);
    }

    private async ValueTask LoadAllianceMembersAsync(
        Guid master, IGuildServerContext context, Guid excludeGuildId = default)
    {
        var members = await context.GetAlliancesAsync(master).ConfigureAwait(false);
        foreach (var guild in members)
        {
            if (guild.Id == excludeGuildId || this.FindGuildContainer(guild.Id) is not null)
            {
                continue;
            }

            var memberContext = this._persistenceContextProvider.CreateNewGuildContext();
            GuildContainer? member = null;
            var registered = false;
            try
            {
                memberContext.Attach(guild);
                member = this.CreateUnpublishedGuildContainer(guild, memberContext);
                await member.LoadMemberNamesAsync().ConfigureAwait(false);
                this.RegisterGuildContainer(member);
                registered = true;
            }
            finally
            {
                if (!registered)
                {
                    if (member is not null)
                    {
                        this._idGenerator.GiveBack((int)member.Id);
                    }

                    memberContext.Dispose();
                }
            }
        }
    }

    private sealed record RemovalResult(uint MasterRuntimeId, bool TargetIsMaster, bool Dissolved);
}
