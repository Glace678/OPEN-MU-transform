// <copyright file="CastleSiegeContext.Persistence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.CastleSiege;

using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Views.CastleSiege;

// Persistence operations for one runtime; lifecycle and persistence ownership stay with the context.
public partial class CastleSiegeContext
{
    /// <summary>
    /// Loads the persistent Castle Siege state and registrations.
    /// </summary>
    public async ValueTask LoadAsync()
    {
        this.SiegeData = await this.LoadDataAsync().ConfigureAwait(false)
            ?? throw new InvalidOperationException("The persistent Castle Siege state does not exist.");
        this.NpcController.InitializePersistentStructures();
        await this.LoadRegistrationsAsync().ConfigureAwait(false);
        await this.LoadFinalGuildListAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Saves the persistent Castle Siege owner and economy state.
    /// </summary>
    public async ValueTask SaveOwnerAsync()
    {
        if (this.SiegeData is null)
        {
            return;
        }

        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(typeof(CastleSiegeData),
            false, this._gameContext.Configuration);
        var persistentData = await context.GetByIdAsync<CastleSiegeData>(this.SiegeData.Id).ConfigureAwait(false)
            ?? throw new InvalidOperationException("The persistent Castle Siege state no longer exists.");

        CopyScalarState(this.SiegeData, persistentData);
        await context.SaveChangesAsync().ConfigureAwait(false);
        this.IsEconomyPersistencePending = false;
    }

    /// <summary>
    /// Replaces the persistent selected-guild list with the current runtime snapshot.
    /// </summary>
    /// <returns>A task that represents the asynchronous save operation.</returns>
    public async ValueTask SaveFinalGuildListAsync()
    {
        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(
            typeof(CastleSiegeData),
            false,
            this._gameContext.Configuration);
        var persistentData = await context.GetByIdAsync<CastleSiegeData>(this.SiegeData.Id).ConfigureAwait(false)
            ?? throw new InvalidOperationException("The persistent Castle Siege state no longer exists.");

        foreach (var oldGuild in persistentData.Guilds.ToList())
        {
            await context.DeleteAsync(oldGuild).ConfigureAwait(false);
        }

        persistentData.Guilds.Clear();
        foreach (var guild in CastleSiegeGuildSelector.OrderFinalGuilds(this.FinalGuildList.Values))
        {
            var persistentGuild = context.CreateNew<CastleSiegeGuild>();
            persistentGuild.GuildId = guild.PersistentGuildId;
            persistentGuild.GuildName = guild.GuildName;
            persistentGuild.Side = guild.Side;
            persistentGuild.Score = guild.Score;
            persistentGuild.IsAllianceMaster = guild.IsAllianceMaster;
            persistentData.Guilds.Add(persistentGuild);
        }

        await context.SaveChangesAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Saves owner/economy state and the selected-guild list in one transaction.
    /// </summary>
    /// <returns>A task that represents the asynchronous save operation.</returns>
    public async ValueTask SaveOwnerAndFinalGuildListAsync()
    {
        if (this.SiegeData is null)
        {
            return;
        }

        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(
            typeof(CastleSiegeData),
            false,
            this._gameContext.Configuration);
        var persistentData = await context.GetByIdAsync<CastleSiegeData>(this.SiegeData.Id).ConfigureAwait(false)
            ?? throw new InvalidOperationException("The persistent Castle Siege state no longer exists.");

        CopyScalarState(this.SiegeData, persistentData);
        foreach (var oldGuild in persistentData.Guilds.ToList())
        {
            await context.DeleteAsync(oldGuild).ConfigureAwait(false);
        }

        persistentData.Guilds.Clear();
        foreach (var guild in CastleSiegeGuildSelector.OrderFinalGuilds(this.FinalGuildList.Values))
        {
            var persistentGuild = context.CreateNew<CastleSiegeGuild>();
            persistentGuild.GuildId = guild.PersistentGuildId;
            persistentGuild.GuildName = guild.GuildName;
            persistentGuild.Side = guild.Side;
            persistentGuild.Score = guild.Score;
            persistentGuild.IsAllianceMaster = guild.IsAllianceMaster;
            persistentData.Guilds.Add(persistentGuild);
        }

        await context.SaveChangesAsync().ConfigureAwait(false);
        this.IsEconomyPersistencePending = false;
    }

    /// <summary>
    /// Updates the persistent NPC states from a complete runtime snapshot.
    /// </summary>
    public async ValueTask SaveNpcStatesAsync()
    {
        if (this.SiegeData is null)
        {
            return;
        }

        this.NpcController.SynchronizeNpcStates();
        var persistedNpcs = this.NpcController.GetRuntimeSnapshot()
            .Where(npc => npc.Definition.IsPersistedToDatabase)
            .ToList();
        if (persistedNpcs.Count == 0 || persistedNpcs.Any(npc => npc.PersistedState is null))
        {
            return;
        }

        var statesToSave = persistedNpcs
            .Select(npc => npc.PersistedState!)
            .ToDictionary(GetNpcKey);

        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(typeof(CastleSiegeData),
            false, this._gameContext.Configuration);
        var persistentData = await context.GetByIdAsync<CastleSiegeData>(this.SiegeData.Id).ConfigureAwait(false)
            ?? throw new InvalidOperationException("The persistent Castle Siege state no longer exists.");

        foreach (var target in persistentData.NpcStates.ToList())
        {
            if (statesToSave.Remove(GetNpcKey(target), out var source))
            {
                CopyNpcState(source, target);
            }
            else
            {
                await context.DeleteAsync(target).ConfigureAwait(false);
                persistentData.NpcStates.Remove(target);
            }
        }

        foreach (var source in statesToSave.Values)
        {
            var target = context.CreateNew<CastleSiegeNpcState>();
            CopyNpcState(source, target);
            persistentData.NpcStates.Add(target);
        }

        await context.SaveChangesAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Deletes all guild registrations of the completed cycle.
    /// </summary>
    public async ValueTask ClearRegistrationsAsync()
    {
        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(
            typeof(CastleSiegeGuildRegistration), false, this._gameContext.Configuration);
        var registrations = await context.GetAsync<CastleSiegeGuildRegistration>().ConfigureAwait(false);
        foreach (var registration in registrations.ToList())
        {
            await context.DeleteAsync(registration).ConfigureAwait(false);
        }

        await context.SaveChangesAsync().ConfigureAwait(false);
        this.RegisteredGuilds.Clear();
    }

    private static void CopyScalarState(CastleSiegeData source, CastleSiegeData target)
    {
        target.OwnerGuildId = source.OwnerGuildId;
        target.IsOccupied = source.IsOccupied;
        target.TaxChaos = source.TaxChaos;
        target.TaxStore = source.TaxStore;
        target.TaxHunt = source.TaxHunt;
        target.IsHuntZoneEnabled = source.IsHuntZoneEnabled;
        target.TributeMoney = source.TributeMoney;
    }

    private static void CopyNpcState(CastleSiegeNpcState source, CastleSiegeNpcState target)
    {
        target.MonsterNumber = source.MonsterNumber;
        target.InstanceId = source.InstanceId;
        target.DefenseLevel = source.DefenseLevel;
        target.RegenLevel = source.RegenLevel;
        target.LifeLevel = source.LifeLevel;
        target.CurrentHp = source.CurrentHp;
    }

    private static (short MonsterNumber, byte InstanceId) GetNpcKey(CastleSiegeNpcState state)
    {
        return (state.MonsterNumber, state.InstanceId);
    }

    private async ValueTask<CastleSiegeData?> LoadDataAsync()
    {
        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(typeof(CastleSiegeData),
            false, this._gameContext.Configuration);
        return (await context.GetAsync<CastleSiegeData>().ConfigureAwait(false)).FirstOrDefault();
    }

    private async ValueTask<CastleSiegeData> CreateDataAsync()
    {
        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(typeof(CastleSiegeData),
            false, this._gameContext.Configuration);
        var data = context.CreateNew<CastleSiegeData>();
        await context.SaveChangesAsync().ConfigureAwait(false);
        return data;
    }

    private async ValueTask LoadRegistrationsAsync()
    {
        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(
            typeof(CastleSiegeGuildRegistration), false, this._gameContext.Configuration);
        var registrations = await context.GetAsync<CastleSiegeGuildRegistration>().ConfigureAwait(false);
        this.RegisteredGuilds.Clear();
        foreach (var registration in registrations)
        {
            this.RegisteredGuilds[registration.GuildId] = registration;
        }
    }

    private async ValueTask LoadFinalGuildListAsync()
    {
        this.FinalGuildList.Clear();
        if (this._gameContext is not IGameServerContext gameServerContext)
        {
            return;
        }

        foreach (var guild in this.SiegeData.Guilds)
        {
            var runtimeGuildId = await gameServerContext.GuildServer
                .GetGuildIdAsync(guild.GuildId)
                .ConfigureAwait(false);
            if (runtimeGuildId == 0)
            {
                continue;
            }

            this.FinalGuildList[runtimeGuildId] = new CastleSiegeGuildParticipant
            {
                GuildId = runtimeGuildId,
                PersistentGuildId = guild.GuildId,
                GuildName = guild.GuildName,
                Side = guild.Side,
                Score = guild.Score,
                IsAllianceMaster = guild.IsAllianceMaster,
            };
        }

        this.InitializeBattleOwner();
    }
}
