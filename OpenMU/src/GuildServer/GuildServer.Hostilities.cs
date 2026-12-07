// <copyright file="GuildServer.Hostilities.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 公会敌对关系写入、查询及仍存关系判断。
// 入口：SetHostilityAsync、GetGuildRelationshipAsync。
// 协作：共享 GuildServer.cs 持有的状态和依赖。
// 保持双容器锁顺序与双向关系持久化行为。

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
    public async ValueTask<bool> SetHostilityAsync(uint guildIdA, uint guildIdB, bool create)
    {
        if (!this._guildDictionary.TryGetValue(guildIdA, out var guildContainerA)
            || !this._guildDictionary.TryGetValue(guildIdB, out var guildContainerB))
        {
            return false;
        }

        try
        {
            using (await this._allianceLock.LockAsync().ConfigureAwait(false))
            using (await LockPairAsync(guildContainerA, guildContainerB).ConfigureAwait(false))
            {
                if (guildContainerA.IsRemoved || guildContainerB.IsRemoved)
                {
                    return false;
                }

                // Both sides are written through context A in a single SaveChanges, so the change
                // is atomic. Writing them via two contexts/SaveChanges could leave one guild
                // persisted as hostile while the other side failed.
                var guildBInContainerA = await guildContainerA.DatabaseContext
                    .GetByIdAsync<Guild>(guildContainerB.Guild.Id).ConfigureAwait(false);
                if (guildBInContainerA is null)
                {
                    return false;
                }

                if (create)
                {
                    guildContainerA.Guild.Hostility = guildBInContainerA;
                    guildBInContainerA.Hostility = guildContainerA.Guild;

                    // Keep context B's in-memory state in sync without a second SaveChanges;
                    // a later save of context B writes the same (idempotent) relationship.
                    var guildAInContainerB = await guildContainerB.DatabaseContext
                        .GetByIdAsync<Guild>(guildContainerA.Guild.Id).ConfigureAwait(false);
                    if (guildAInContainerB is not null)
                    {
                        guildContainerB.Guild.Hostility = guildAInContainerB;
                    }
                }
                else
                {
                    guildContainerA.Guild.Hostility = null;
                    guildBInContainerA.Hostility = null;
                    guildContainerB.Guild.Hostility = null;
                }

                await guildContainerA.DatabaseContext.SaveChangesAsync().ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error when setting hostility.");
            return false;
        }

        // Compute all alliance members for both sides to propagate transitive hostility
        var allianceIdsA = this.GetAllianceMemberIds(guildIdA);
        var allianceIdsB = this.GetAllianceMemberIds(guildIdB);

        // When removing a hostility, only notify game servers if no other cross-alliance
        // hostility remains between the two alliances (transitive rule: if any pair is still
        // hostile all members of both alliances are still rivals).
        if (!create && this.AreAlliancesStillHostile(allianceIdsA, allianceIdsB))
        {
            return true;
        }

        await this._changePublisher.GuildHostilityChangedAsync(guildIdA, allianceIdsA, guildIdB, allianceIdsB, create)
            .ConfigureAwait(false);

        return true;
    }

    /// <inheritdoc />
    public async ValueTask<GuildRelationship> GetGuildRelationshipAsync(uint guild1Id, uint guild2Id)
    {
        using var alliance = await this._allianceLock.LockAsync().ConfigureAwait(false);
        if (!this._guildDictionary.TryGetValue(guild1Id, out var first)
            || !this._guildDictionary.TryGetValue(guild2Id, out var second))
        {
            return GuildRelationship.None;
        }

        var firstMaster = this._alliances.GetMaster(first.Id);
        var secondMaster = this._alliances.GetMaster(second.Id);
        if (firstMaster != Guid.Empty && firstMaster == secondMaster)
        {
            return GuildRelationship.Union;
        }

        return this.HasHostility(first.Guild, second.Guild.Id, secondMaster)
            || this.HasHostility(second.Guild, first.Guild.Id, firstMaster)
            ? GuildRelationship.Rival
            : GuildRelationship.None;
    }

    private bool HasHostility(Guild aggressor, Guid targetId, Guid targetMaster)
    {
        if (aggressor.Hostility is not Guild hostile)
        {
            return false;
        }

        return hostile.Id == targetId || (targetMaster != Guid.Empty
            && this._guildIdMapping.TryGetValue(hostile.Id, out var hostileRuntime)
            && this._alliances.GetMaster(hostileRuntime) == targetMaster);
    }

    /// <summary>
    /// Returns <c>true</c> if any guild in <paramref name="allianceIdsA"/> still has a
    /// hostility relationship pointing to any guild in <paramref name="allianceIdsB"/>,
    /// or vice versa.  Used to avoid sending a spurious "no longer rivals" notification
    /// when only one of several cross-alliance hostilities has been removed.
    /// </summary>
    private bool AreAlliancesStillHostile(IReadOnlyList<uint> allianceIdsA, IReadOnlyList<uint> allianceIdsB)
    {
        var setB = new HashSet<Guid>(
            allianceIdsB
                .Select(id => this._guildDictionary.TryGetValue(id, out var c) ? c.Guild.Id : Guid.Empty)
                .Where(g => g != Guid.Empty));

        // Check A→B direction
        foreach (var idA in allianceIdsA)
        {
            if (this._guildDictionary.TryGetValue(idA, out var cA)
                && cA.Guild.Hostility is Guild hA
                && setB.Contains(hA.Id))
            {
                return true;
            }
        }

        // Check B→A direction (only build setA if not already returned)
        var setA = new HashSet<Guid>(
            allianceIdsA
                .Select(id => this._guildDictionary.TryGetValue(id, out var c) ? c.Guild.Id : Guid.Empty)
                .Where(g => g != Guid.Empty));

        foreach (var idB in allianceIdsB)
        {
            if (this._guildDictionary.TryGetValue(idB, out var cB)
                && cB.Guild.Hostility is Guild hB
                && setA.Contains(hB.Id))
            {
                return true;
            }
        }

        return false;
    }
}
