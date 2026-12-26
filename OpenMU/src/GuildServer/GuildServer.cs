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
    private readonly ConcurrentDictionary<string, uint> _guildNames = new(StringComparer.OrdinalIgnoreCase);
    private readonly GuildAllianceIndex _alliances = new();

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

        var master = this._alliances.GetMaster(guildId);
        return ValueTask.FromResult<Guid?>(master != Guid.Empty ? master : guild.Guild.Id);
    }

    /// <inheritdoc/>
    public ValueTask<uint> GetGuildIdByNameAsync(string guildName)
        => ValueTask.FromResult(string.IsNullOrEmpty(guildName) ? 0U : this._guildNames.GetValueOrDefault(guildName));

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
    public async ValueTask<bool> CreateGuildAsync(
        string name, string masterName, Guid masterId, byte[] logo, byte serverId)
    {
        var context = this._persistenceContextProvider.CreateNewGuildContext();
        var contextTransferred = false;
        try
        {
            var container = await this.TryCreateGuildAsync(name, masterName, masterId, logo, serverId, context)
                .ConfigureAwait(false);
            if (container is null)
            {
                return false;
            }

            contextTransferred = true;
            var status = new GuildMemberStatus(container.Id, GuildPosition.GuildMaster);
            await this._changePublisher.AssignGuildToPlayerAsync(serverId, masterName, status).ConfigureAwait(false);
            return true;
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

    private async ValueTask<GuildContainer?> TryCreateGuildAsync(
        string name, string masterName, Guid masterId, byte[] logo, byte serverId, IGuildServerContext context)
    {
        using var creation = await this._createContainerLock.LockAsync().ConfigureAwait(false);
        if (this._guildNames.ContainsKey(name) || await context.GuildWithNameExistsAsync(name).ConfigureAwait(false))
        {
            this._logger.LogWarning("Could not create guild {Name}: this name is already in use.", name);
            return null;
        }

        var guild = context.CreateNew<Guild>();
        guild.Name = name;
        guild.Logo = logo;
        var master = context.CreateNew<GuildMember>(masterId);
        master.Status = GuildPosition.GuildMaster;
        master.GuildId = guild.Id;
        guild.Members.Add(master);
        if (!await context.SaveChangesAsync().ConfigureAwait(false))
        {
            return null;
        }

        var container = this.CreateUnpublishedGuildContainer(guild, context);
        container.SetServerId(masterId, serverId);
        container.Members[masterId].PlayerName = masterName;
        this.RegisterGuildContainer(container);
        return container;
    }

    private async ValueTask<GuildContainer?> GetOrCreateGuildContainerAsync(Guid guildId)
    {
        if (this.FindGuildContainer(guildId) is { } guild)
        {
            return guild;
        }

        using var alliance = await this._allianceLock.LockAsync().ConfigureAwait(false);
        return await this.CreateGuildContainerAsync(guildId).ConfigureAwait(false);
    }

    private GuildContainer? FindGuildContainer(Guid guildId)
        => this._guildIdMapping.TryGetValue(guildId, out var runtimeId)
            && this._guildDictionary.TryGetValue(runtimeId, out var container) ? container : null;

    private async ValueTask<GuildContainer?> CreateGuildContainerAsync(Guid guildId)
    {
        using var l = await this._createContainerLock.LockAsync().ConfigureAwait(false);
        if (this._guildIdMapping.TryGetValue(guildId, out var existingId)
            && this._guildDictionary.TryGetValue(existingId, out var existingContainer))
        {
            return existingContainer;
        }

        var context = this._persistenceContextProvider.CreateNewGuildContext();
        GuildContainer? guild = null;
        var registered = false;
        try
        {
            var guildinfo = await context.GetByIdAsync<Guild>(guildId).ConfigureAwait(false);
            if (guildinfo is null)
            {
                this._logger.LogWarning("GuildMemberEnter: Guild {0} not found", guildId);
                return null;
            }

            guild = this.CreateUnpublishedGuildContainer(guildinfo, context);
            await guild.LoadMemberNamesAsync().ConfigureAwait(false);

            var allianceMasterId = guildinfo.AllianceGuild?.GetId() ?? Guid.Empty;
            if (allianceMasterId != Guid.Empty)
            {
                await this.LoadAllianceMembersAsync(allianceMasterId, context, guildinfo.Id).ConfigureAwait(false);
            }

            this.RegisterGuildContainer(guild);
            registered = true;
            if (allianceMasterId != Guid.Empty)
            {
                this._fullyLoadedAllianceIds.TryAdd(allianceMasterId, 0);
            }

            return guild;
        }
        finally
        {
            if (!registered)
            {
                if (guild is not null)
                {
                    this._idGenerator.GiveBack((int)guild.Id);
                }

                context.Dispose();
            }
        }
    }

    private GuildContainer CreateUnpublishedGuildContainer(Guild guild, IGuildServerContext databaseContext)
    {
        var id = (uint)this._idGenerator.GenerateId();
        return new GuildContainer(guild, id, databaseContext);
    }

    private void RegisterGuildContainer(GuildContainer guildContainer)
    {
        var id = guildContainer.Id;
        var guild = guildContainer.Guild;
        this._guildDictionary.Add(id, guildContainer);
        this._guildIdMapping.Add(guild.Id, id);
        if (!string.IsNullOrEmpty(guild.Name))
        {
            this._guildNames.TryAdd(guild.Name, id);
        }

        this._alliances.Update([(id, GetAllianceMasterGuid(guild))]);
    }

    private void RemoveGuildContainer(GuildContainer guildContainer)
    {
        if (guildContainer.IsRemoved)
        {
            return;
        }

        guildContainer.IsRemoved = true;
        var master = this._alliances.GetMaster(guildContainer.Id);
        if (master != Guid.Empty)
        {
            this._fullyLoadedAllianceIds.TryRemove(master, out _);
        }

        this._alliances.Update([(guildContainer.Id, Guid.Empty)]);
        if (guildContainer.Guild.Name is { } name)
        {
            this._guildNames.TryRemove(new KeyValuePair<string, uint>(name, guildContainer.Id));
        }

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
