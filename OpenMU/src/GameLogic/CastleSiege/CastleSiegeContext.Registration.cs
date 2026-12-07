// <copyright file="CastleSiegeContext.Registration.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.CastleSiege;

using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Views.CastleSiege;

// Registration operations for one runtime; lifecycle and persistence ownership stay with the context.
public partial class CastleSiegeContext
{
    /// <summary>
    /// Creates and persists a guild registration.
    /// </summary>
    /// <param name="guildId">The persistent guild identifier.</param>
    /// <param name="guildName">The guild name.</param>
    /// <returns>The created registration.</returns>
    internal async ValueTask<CastleSiegeGuildRegistration> AddRegistrationAsync(Guid guildId, string guildName)
    {
        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(
            typeof(CastleSiegeGuildRegistration),
            false,
            this._gameContext.Configuration);
        var registration = context.CreateNew<CastleSiegeGuildRegistration>();
        registration.GuildId = guildId;
        registration.GuildName = guildName;

        // Registration orders stay monotonic for one cycle and are intentionally not compacted after unregistration.
        registration.RegistrationOrder = this.RegisteredGuilds.IsEmpty
            ? 1
            : this.RegisteredGuilds.Values.Max(entry => entry.RegistrationOrder) + 1;
        await context.SaveChangesAsync().ConfigureAwait(false);
        this.RegisteredGuilds[guildId] = registration;
        return registration;
    }

    /// <summary>
    /// Deletes a persisted guild registration.
    /// </summary>
    /// <param name="registration">The registration.</param>
    internal async ValueTask RemoveRegistrationAsync(CastleSiegeGuildRegistration registration)
    {
        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(
            typeof(CastleSiegeGuildRegistration),
            false,
            this._gameContext.Configuration);
        var persistentRegistration = await context.GetByIdAsync<CastleSiegeGuildRegistration>(registration.Id)
            .ConfigureAwait(false);
        if (persistentRegistration is not null)
        {
            await context.DeleteAsync(persistentRegistration).ConfigureAwait(false);
            await context.SaveChangesAsync().ConfigureAwait(false);
        }

        this.RegisteredGuilds.TryRemove(registration.GuildId, out _);
    }

    /// <summary>
    /// Decrements and persists the submitted mark count again, e.g. when the item removal of the
    /// corresponding submission failed after the mark had already been persisted.
    /// </summary>
    /// <param name="registration">The registration.</param>
    /// <returns>The updated mark count, or <see langword="null"/> if the registration no longer exists.</returns>
    internal async ValueTask<int?> DecrementMarksAsync(CastleSiegeGuildRegistration registration)
    {
        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(
            typeof(CastleSiegeGuildRegistration),
            false,
            this._gameContext.Configuration);
        if (await context.GetByIdAsync<CastleSiegeGuildRegistration>(registration.Id)
            .ConfigureAwait(false) is not { } persistentRegistration)
        {
            this.RegisteredGuilds.TryRemove(registration.GuildId, out _);
            return null;
        }

        persistentRegistration.Marks = Math.Max(0, persistentRegistration.Marks - 1);
        await context.SaveChangesAsync().ConfigureAwait(false);
        registration.Marks = persistentRegistration.Marks;
        return registration.Marks;
    }

    /// <summary>
    /// Increments and persists the submitted mark count.
    /// </summary>
    /// <param name="registration">The registration.</param>
    /// <returns>The updated mark count, or <see langword="null"/> if the registration no longer exists.</returns>
    internal async ValueTask<int?> IncrementMarksAsync(CastleSiegeGuildRegistration registration)
    {
        using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(
            typeof(CastleSiegeGuildRegistration),
            false,
            this._gameContext.Configuration);
        if (await context.GetByIdAsync<CastleSiegeGuildRegistration>(registration.Id)
            .ConfigureAwait(false) is not { } persistentRegistration)
        {
            this.RegisteredGuilds.TryRemove(registration.GuildId, out _);
            return null;
        }

        persistentRegistration.Marks++;
        await context.SaveChangesAsync().ConfigureAwait(false);
        registration.Marks = persistentRegistration.Marks;
        return registration.Marks;
    }
}
