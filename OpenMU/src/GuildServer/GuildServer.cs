// <copyright file="GuildServer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 公会服务身份查找、缓存生命周期与跨分部锁。
// 入口：IGuildServer 的 GetGuildAsync、CreateGuildAsync。
// Membership 更新成员在线状态；Alliances 与 Hostilities 负责关系。
// 内存公会编号和数据库 Guid 是不同的标识；不可混用。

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

/// <summary>
/// GuildServer which is managing the guilds. All Guilds of online guild members will be cached here.
/// The server needs to be aware when characters leave or enter the world, so a connection to a
/// GameServer is required.
/// </summary>
public partial class GuildServer : IGuildServer
{
    /// <summary>
    /// The server id value that is used to indicate that the guild member is offline.
    /// </summary>
    public static readonly byte OfflineServerId = 0xFF;

    private readonly ILogger<GuildServer> _logger;

    private readonly AsyncLock _createContainerLock = new AsyncLock();

    private readonly AsyncLock _allianceLock = new AsyncLock();

    private readonly ConcurrentDictionary<Guid, byte> _fullyLoadedAllianceIds = new();

    private readonly IDictionary<uint, GuildContainer> _guildDictionary;

    private readonly IDictionary<Guid, uint> _guildIdMapping;

    private readonly IdGenerator _idGenerator;

    private readonly IGuildChangePublisher _changePublisher;

    private readonly IPersistenceContextProvider _persistenceContextProvider;

    /// <summary>
    /// Initializes a new instance of the <see cref="GuildServer" /> class.
    /// </summary>
    /// <param name="changePublisher">The change publisher.</param>
    /// <param name="persistenceContextProvider">The persistence context provider.</param>
    /// <param name="logger">The logger.</param>
    public GuildServer(IGuildChangePublisher changePublisher, IPersistenceContextProvider persistenceContextProvider,
        ILogger<GuildServer> logger)
    {
        this._changePublisher = changePublisher;
        this._persistenceContextProvider = persistenceContextProvider;
        this._logger = logger;
        this._guildDictionary = new ConcurrentDictionary<uint, GuildContainer>();
        this._idGenerator = new IdGenerator(1, int.MaxValue)
        {
            ReUseSetting = IdGenerator.ReUsePolicy.ReUseWhenExceeded,
        };
        this._guildIdMapping = new ConcurrentDictionary<Guid, uint>();
    }

    /// <inheritdoc/>
    public async ValueTask<bool> GuildExistsAsync(string guildName)
    {
        using var context = this._persistenceContextProvider.CreateNewGuildContext();
        return await context.GuildWithNameExistsAsync(guildName).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask<Interfaces.Guild?> GetGuildAsync(uint guildId)
    {
        if (this._guildDictionary.TryGetValue(guildId, out var guild))
        {
            return guild.Guild;
        }

        return null;
    }

    /// <inheritdoc/>
    public async ValueTask<uint> GetGuildIdAsync(Guid guildId)
    {
        return await this.GetOrCreateGuildContainerAsync(guildId).ConfigureAwait(false) is { } guild
            ? guild.Id
            : 0;
    }

    /// <inheritdoc/>
    public ValueTask<Guid?> GetPersistentGuildIdAsync(uint guildId)
    {
        return ValueTask.FromResult(
            this._guildDictionary.TryGetValue(guildId, out var guild)
                ? (Guid?)guild.Guild.Id
                : null);
    }

    /// <inheritdoc/>
    public ValueTask<Guid?> GetPersistentAllianceMasterGuildIdAsync(uint guildId)
    {
        if (!this._guildDictionary.TryGetValue(guildId, out var guild))
        {
            return ValueTask.FromResult<Guid?>(null);
        }

        return ValueTask.FromResult<Guid?>(
            guild.Guild.AllianceGuild is Guild allianceMaster
                ? allianceMaster.Id
                : guild.Guild.Id);
    }

    /// <inheritdoc/>
    public async ValueTask<uint> GetGuildIdByNameAsync(string guildName)
    {
        var guild = this._guildDictionary
            .FirstOrDefault(x => string.Equals(x.Value.Guild.Name, guildName, StringComparison.OrdinalIgnoreCase));

        return guild.Key;
    }

    /// <inheritdoc />
    public async ValueTask IncreaseGuildScoreAsync(uint guildId, int amount)
    {
        if (amount > 0
            && this._guildDictionary.TryGetValue(guildId, out var guildContainer))
        {
            using var l = await guildContainer.Lock.LockAsync().ConfigureAwait(false);
            if (guildContainer.IsRemoved)
            {
                return;
            }

            guildContainer.Guild.Score += amount;
            await guildContainer.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public async ValueTask<bool> CreateGuildAsync(string name, string masterName, Guid masterId, byte[] logo,
        byte serverId)
    {
        var context = this._persistenceContextProvider.CreateNewGuildContext();
        var contextTransferred = false;
        try
        {
            if (await context.GuildWithNameExistsAsync(name).ConfigureAwait(false))
            {
                this._logger.LogWarning("Could not create guild, a guild with the name '{0}' already exists.", name);
                return false;
            }

            var guild = context.CreateNew<Guild>();
            guild.Name = name;
            guild.Logo = logo;

            var masterGuildMemberInfo = context.CreateNew<GuildMember>(masterId);
            masterGuildMemberInfo.Status = GuildPosition.GuildMaster;
            masterGuildMemberInfo.GuildId = guild.Id;
            guild.Members.Add(masterGuildMemberInfo);

            if (await context.SaveChangesAsync().ConfigureAwait(false))
            {
                var container = this.CreateGuildContainer(guild, context);
                contextTransferred = true;
                container.SetServerId(masterId, serverId);
                container.Members[masterId].PlayerName = masterName;
                var status = new GuildMemberStatus(container.Id, GuildPosition.GuildMaster);
                await this._changePublisher.AssignGuildToPlayerAsync(serverId, masterName, status).ConfigureAwait(
                    false);
                return true;
            }

            return false;
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error when creating a guild with name '{0}'.", name);
            return false;
        }
        finally
        {
            if (!contextTransferred)
            {
                context.Dispose();
            }
        }
    }

    /// <summary>
    /// Removes a guild from the server and the database.
    /// First we are trying to get the guild out of our dictionary.
    /// We are assuming that all guilds are in the dictionary, because
    /// we are holding all guilds of all ingame-characters in it.
    /// So this method is only called usefully from the gameserver itself,
    /// by player interaction.
    /// </summary>
    /// <param name="guildContainer">The container of the guild which should be deleted.</param>
    private static async ValueTask<IDisposable> LockPairAsync(GuildContainer first, GuildContainer second)
    {
        if (ReferenceEquals(first, second))
        {
            return await first.Lock.LockAsync().ConfigureAwait(false);
        }

        if (first.Id > second.Id)
        {
            (first, second) = (second, first);
        }

        var firstLock = await first.Lock.LockAsync().ConfigureAwait(false);
        try
        {
            var secondLock = await second.Lock.LockAsync().ConfigureAwait(false);
            return new CombinedLock(firstLock, secondLock);
        }
        catch
        {
            firstLock.Dispose();
            throw;
        }
    }

    private async ValueTask DeleteGuildAsync(GuildContainer guildContainer)
    {
        // If this guild is alliance master, disband the alliance first
        if (IsAllianceMaster(guildContainer.Guild))
        {
            await this.DisbandAllianceAsync(guildContainer.Id).ConfigureAwait(false);
        }
        else if (guildContainer.Guild.AllianceGuild is not null)
        {
            await this.RemoveAllianceAsync(guildContainer.Id).ConfigureAwait(false);
        }

        using (await guildContainer.Lock.LockAsync().ConfigureAwait(false))
        {
            if (guildContainer.IsRemoved)
            {
                return;
            }

            if (guildContainer.Guild.AllianceGuild is not null)
            {
                guildContainer.Guild.AllianceGuild = null;
                await guildContainer.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
            }

            // The hostility reference is a nullable foreign key without a database delete rule.
            // Other guilds may still point at this one, and those rows are not necessarily part of
            // the current change tracker, so clear the incoming references explicitly.
            var deletedGuildId = guildContainer.Guild.Id;
            var hostileGuilds = (await guildContainer.DatabaseContext.GetAsync<Guild>().ConfigureAwait(false))
                .Where(guild => guild.Hostility is DataModel.Entities.Guild hostile && hostile.Id == deletedGuildId)
                .ToList();
            foreach (var hostileGuild in hostileGuilds)
            {
                hostileGuild.Hostility = null;
            }

            foreach (var container in this._guildDictionary.Values)
            {
                if (container.Guild.Hostility is DataModel.Entities.Guild cachedHostility
                    && cachedHostility.Id == deletedGuildId)
                {
                    container.Guild.Hostility = null;
                }
            }

            if (hostileGuilds.Count > 0)
            {
                await guildContainer.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
            }

            await guildContainer.DatabaseContext.DeleteAsync(guildContainer.Guild).ConfigureAwait(false);
            await guildContainer.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
            this.RemoveGuildContainer(guildContainer);
        }

        await this._changePublisher.GuildDeletedAsync(guildContainer.Id).ConfigureAwait(false);

        // TODO: Inform gameServers that guildwar/hostility ended
    }

    private async ValueTask<GuildContainer?> GetOrCreateGuildContainerAsync(Guid guildId)
    {
        if (!this._guildIdMapping.TryGetValue(guildId, out var shortGuildId)
            || !this._guildDictionary.TryGetValue(shortGuildId, out var guild))
        {
            guild = await this.CreateGuildContainerAsync(guildId).ConfigureAwait(false);
        }

        return guild;
    }

    private async ValueTask<GuildContainer?> CreateGuildContainerAsync(Guid guildId)
    {
        using var l = await this._createContainerLock.LockAsync();
        if (this._guildIdMapping.TryGetValue(guildId, out var existingId)
            && this._guildDictionary.TryGetValue(existingId, out var existingContainer))
        {
            return existingContainer;
        }

        var context = this._persistenceContextProvider.CreateNewGuildContext();
        var guildinfo = await context.GetByIdAsync<Guild>(guildId).ConfigureAwait(false);
        if (guildinfo is null)
        {
            this._logger.LogWarning("GuildMemberEnter: Guild {0} not found", guildId);
            context.Dispose();
            return null;
        }

        var guild = this.CreateGuildContainer(guildinfo, context);
        await guild.LoadMemberNamesAsync().ConfigureAwait(false);

        if (guildinfo.AllianceGuild is { } allianceMaster)
        {
            var allianceMasterId = allianceMaster.GetId();
            var allianceGuilds = await context.GetAlliancesAsync(allianceMasterId).ConfigureAwait(false);
            foreach (var allianceGuild in allianceGuilds)
            {
                if (!this._guildIdMapping.ContainsKey(allianceGuild.GetId()))
                {
                    var allyContext = this._persistenceContextProvider.CreateNewGuildContext();
                    allyContext.Attach(allianceGuild);
                    var allyGuild = this.CreateGuildContainer(allianceGuild, allyContext);
                    await allyGuild.LoadMemberNamesAsync().ConfigureAwait(false);
                }
            }

            this._fullyLoadedAllianceIds.TryAdd(allianceMasterId, 0);
        }

        return guild;
    }

    private GuildContainer CreateGuildContainer(Guild guild, IGuildServerContext databaseContext)
    {
        var id = (uint)this._idGenerator.GenerateId();

        var guildContainer = new GuildContainer(guild, id, databaseContext);
        this._guildDictionary.Add(id, guildContainer);
        this._guildIdMapping.Add(guild.Id, id);

        return guildContainer;
    }

    private void RemoveGuildContainer(GuildContainer guildContainer)
    {
        if (guildContainer.IsRemoved)
        {
            return;
        }

        guildContainer.IsRemoved = true;
        this._guildDictionary.Remove(guildContainer.Id);
        this._guildIdMapping.Remove(guildContainer.Guild.Id);
        this._idGenerator.GiveBack((int)guildContainer.Id);
        guildContainer.DatabaseContext.Dispose();
    }

    private sealed class CombinedLock(IDisposable first, IDisposable second) : IDisposable
    {
        public void Dispose()
        {
            second.Dispose();
            first.Dispose();
        }
    }
}
