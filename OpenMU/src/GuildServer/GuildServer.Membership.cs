// <copyright file="GuildServer.Membership.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 公会成员名单、职位及上下线广播。
// 入口：CreateGuildMemberAsync、PlayerEnteredGameAsync。
// 协作：共享 GuildServer.cs 持有的状态和依赖。
// 持久化、更新在线索引和发布事件的顺序保持不变。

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
    /// <inheritdoc/>
    public async ValueTask CreateGuildMemberAsync(uint guildId, Guid characterId, string characterName,
        GuildPosition role, byte serverId)
    {
        try
        {
            if (this._guildDictionary.TryGetValue(guildId, out var guild))
            {
                GuildPosition assignedStatus;
                using (await guild.Lock.LockAsync().ConfigureAwait(false))
                {
                    if (guild.IsRemoved)
                    {
                        return;
                    }

                    // Atomically claim the membership so two concurrent registrations for the same
                    // player can't both pass the check and add the member twice.
                    if (!guild.Members.TryAdd(characterId, new GuildListEntry { PlayerName = characterName,
                        PlayerPosition = role, ServerId = serverId }))
                    {
                        this._logger.LogWarning("Guildmember already exists: {0}", characterName);
                        return;
                    }

                    GuildMember? guildMember = null;
                    try
                    {
                        guildMember = guild.DatabaseContext.CreateNew<GuildMember>();
                        guildMember.Id = characterId;
                        guildMember.Status = role;
                        guildMember.GuildId = guild.Guild.Id;
                        guild.Guild.Members.Add(guildMember);

                        await guild.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
                        assignedStatus = guildMember.Status;
                    }
                    catch
                    {
                        guild.Members.Remove(characterId);
                        if (guildMember is not null)
                        {
                            guild.Guild.Members.Remove(guildMember);
                        }

                        throw;
                    }
                }

                await this._changePublisher.AssignGuildToPlayerAsync(serverId, characterName, new GuildMemberStatus(
                    guildId, assignedStatus)).ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error when creating a guild member.");
        }
    }

    /// <inheritdoc/>
    public async ValueTask ChangeGuildMemberPositionAsync(uint guildId, Guid characterId, GuildPosition role)
    {
        try
        {
            if (this._guildDictionary.TryGetValue(guildId, out var guild))
            {
                using var l = await guild.Lock.LockAsync().ConfigureAwait(false);
                if (guild.IsRemoved)
                {
                    return;
                }

                var guildMember = guild.Guild.Members.FirstOrDefault(m => m.Id == characterId);
                if (guildMember != null)
                {
                    guildMember.Status = role;
                    await guild.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
                    if (guild.Members.TryGetValue(characterId, out var listEntry))
                    {
                        listEntry.PlayerPosition = role;
                    }
                }
            }
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error when saving a changed guild member.");
        }
    }

    /// <inheritdoc />
    public async ValueTask PlayerEnteredGameAsync(Guid characterId, string characterName, byte serverId)
    {
        using var tempContext = this._persistenceContextProvider.CreateNewGuildContext();
        var guildMember = await tempContext.GetByIdAsync<GuildMember>(characterId).ConfigureAwait(
            false); // we use the same id for Character.Id and GuildMemberInfo.Id
        if (guildMember is not null)
        {
            var guildId = await this.GuildMemberEnterGameAsync(guildMember.GuildId, guildMember.Id, serverId)
                .ConfigureAwait(false);
            var status = new GuildMemberStatus(guildId, guildMember.Status);
            await this._changePublisher.AssignGuildToPlayerAsync(serverId, characterName, status).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public async ValueTask GuildMemberLeftGameAsync(uint guildId, Guid guildMemberId, byte serverId)
    {
        if (this._guildDictionary.TryGetValue(guildId, out var guild))
        {
            using var l = await guild.Lock.LockAsync().ConfigureAwait(false);
            if (guild.IsRemoved)
            {
                return;
            }

            guild.SetServerId(guildMemberId, OfflineServerId);

            // Keep alliances in memory for simplicity.
            if (guild.Members.Values.All(member => member.ServerId == OfflineServerId)
                && guild.Guild.AllianceGuild is null)
            {
                this.RemoveGuildContainer(guild);
            }
        }
    }

    /// <inheritdoc/>
    public async ValueTask<IImmutableList<GuildListEntry>> GetGuildListAsync(uint guildId)
    {
        if (!this._guildDictionary.TryGetValue(guildId, out var guildContainer))
        {
            return ImmutableList<GuildListEntry>.Empty;
        }

        return guildContainer.Members.Values.ToImmutableList();
    }

    /// <inheritdoc/>
    public async ValueTask KickMemberAsync(uint guildId, string playerName)
    {
        if (!this._guildDictionary.TryGetValue(guildId, out var guildContainer))
        {
            this._logger.LogWarning($"Guild {guildId} not found, so Player {playerName} can't be kicked.");
            return;
        }

        var deleteEntireGuild = false;
        using (await guildContainer.Lock.LockAsync().ConfigureAwait(false))
        {
            if (guildContainer.IsRemoved)
            {
                return;
            }

            var kvp = guildContainer.Members.FirstOrDefault(m => m.Value.PlayerName == playerName);
            if (default(KeyValuePair<Guid, GuildListEntry>).Equals(kvp))
            {
                this._logger.LogWarning($"Guild {guildId} and Player {playerName} not found, so it can't be kicked.");
                return;
            }

            var member = kvp.Value;
            if (member.PlayerPosition == GuildPosition.GuildMaster)
            {
                deleteEntireGuild = true;
            }
            else
            {
                guildContainer.Members.Remove(kvp.Key);

                var guildMember = guildContainer.Guild.Members.FirstOrDefault(m => m.Id == kvp.Key);
                if (guildMember != null)
                {
                    await guildContainer.DatabaseContext.DeleteAsync(guildMember).ConfigureAwait(false);
                    await guildContainer.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
                }
            }
        }

        if (deleteEntireGuild)
        {
            await this.DeleteGuildAsync(guildContainer).ConfigureAwait(false);
            return;
        }

        await this._changePublisher.GuildPlayerKickedAsync(playerName).ConfigureAwait(false);
    }

    /// <inheritdoc />
    public async ValueTask<GuildPosition> GetGuildPositionAsync(Guid characterId)
    {
        using var tempContext = this._persistenceContextProvider.CreateNewGuildContext();
        var guildMember = await tempContext.GetByIdAsync<GuildMember>(characterId).ConfigureAwait(
            false); // we use the same id for Character.Id and GuildMemberInfo.Id
        return guildMember?.Status ?? GuildPosition.Undefined;
    }

    private async ValueTask<uint> GuildMemberEnterGameAsync(Guid guildId, Guid characterId, byte serverId)
    {
        var guild = await this.GetOrCreateGuildContainerAsync(guildId).ConfigureAwait(false);
        if (guild is null)
        {
            throw new ArgumentException($"Guild not found. Id: {guildId}", nameof(guildId));
        }

        guild.SetServerId(characterId, serverId);
        return guild.Id;
    }
}
