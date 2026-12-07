// <copyright file="BotFeaturePlugIn.Startup.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Generate, purge and bring up configured bot accounts.
// Entry: Startup and purge branches.
// Collaborators: BotManager, BotGenerator and the scheduler clock.
// Invariant: Only the owning server generates persistent bots.
namespace MUnique.OpenMU.GameLogic.Bots;

using System.Collections.Concurrent;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;

/// <summary>Generate, purge and bring up configured bot accounts.</summary>
public partial class BotFeaturePlugIn
{
    private static async ValueTask EnsurePopulationAsync(
        BotConfiguration configuration,
        BotGenerator generator,
        ILogger logger)
    {
        try
        {
            var profile = BotStartupProfile.For(configuration.StartAsFreshCharacters);
            var created = await generator.EnsureBotsAsync(
                configuration.NumberOfAccounts,
                configuration.MaxCharactersPerAccount,
                profile).ConfigureAwait(false);
            if (created > 0)
            {
                logger.LogInformation("Generated {Created} new bot account(s).", created);
            }
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Failed to generate the bot population.");
        }
    }

    private static async ValueTask<(int Started, int Total)> SpawnPartitionAsync(
        GameContext gameContext,
        ServerState state,
        BotServerPartition partition,
        BotConfiguration configuration,
        ILogger logger)
    {
        var charactersPerAccount = Math.Clamp(
            Math.Min(configuration.MaxCharactersPerAccount, gameContext.Configuration.MaximumCharactersPerAccount),
            1,
            BotConfiguration.MaxCharactersPerAccountLimit);

        var started = 0;
        var end = partition.FirstAccount + partition.AccountCount;
        for (var index = partition.FirstAccount; index < end; index++)
        {
            var loginName = BotGenerator.GetLoginName(index);
            for (byte slot = 0; slot < charactersPerAccount; slot++)
            {
                if (await TrySpawnBotAsync(gameContext, state, loginName, slot, logger).ConfigureAwait(false))
                {
                    started++;
                }
            }
        }

        return (started, partition.AccountCount * charactersPerAccount);
    }

    private static async ValueTask<bool> TrySpawnBotAsync(
        GameContext gameContext,
        ServerState state,
        string loginName,
        byte slot,
        ILogger logger)
    {
        try
        {
            if (await state.Manager.SpawnBotAsync(gameContext, loginName, slot).ConfigureAwait(false))
            {
                return true;
            }

            // An account not yet generated is retried by maintenance.
            state.PendingRespawns.Enqueue((loginName, slot));
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Failed to spawn bot for account '{LoginName}' (slot {Slot}).", loginName, slot);
        }

        return false;
    }

    private static async ValueTask<int> SpawnProofOfConceptAsync(
        GameContext gameContext,
        ServerState state,
        BotConfiguration configuration,
        ILogger logger)
    {
        var started = 0;
        foreach (var loginName in configuration.ParseProofOfConceptAccounts())
        {
            try
            {
                if (await state.Manager.SpawnBotAsync(gameContext, loginName).ConfigureAwait(false))
                {
                    started++;
                }
            }
            catch (Exception ex)
            {
                logger.LogError(ex, "Failed to spawn proof-of-concept bot for account '{LoginName}'.", loginName);
            }
        }

        return started;
    }

    /// <summary>
    /// Carries out a requested purge: every bot account is deleted and the feature switches itself off,
    /// so the population is NOT generated again - the difference to <see cref="BotConfiguration.ResetBots"/>.
    /// Works with the feature enabled or disabled, and whatever number of accounts is configured.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    /// <param name="state">The state of this server.</param>
    /// <param name="configuration">The bot configuration.</param>
    private async ValueTask PurgeAsync(GameContext gameContext, ServerState state, BotConfiguration configuration)
    {
        if (this._timeProvider.GetUtcNow().UtcDateTime < state.NextRunUtc)
        {
            // The same head start the startup pass gets - and where a failed purge backs off to.
            return;
        }

        // The bots have to be gone before their accounts are: one which is still online would go on
        // saving a character whose row is about to be deleted.
        await this.StopBotsAsync(gameContext, state, "the bot population is being purged").ConfigureAwait(false);
        if (state.Manager.BotCount > 0
            || Interlocked.CompareExchange(
                ref state.StartupState,
                (int)StartupPhase.InProgress,
                (int)StartupPhase.NotStarted) != (int)StartupPhase.NotStarted)
        {
            // A startup pass still holds the state machine; retried on one of the next ticks.
            return;
        }

        var logger = gameContext.LoggerFactory.CreateLogger(this.GetType().Name);
        using var scope = logger.BeginScope(gameContext);
        try
        {
            var partition = await BotServerPartition.CreateAsync(gameContext, configuration, logger)
                .ConfigureAwait(false);
            if (!partition.IsGenerator)
            {
                // Another server deletes the accounts and clears the flags. This one only had to stop
                // its own bots; the switched-off feature keeps it from starting them again.
                return;
            }

            var generator = new BotGenerator(gameContext, logger);
            var deleted = await generator.DeleteAllBotsAsync().ConfigureAwait(false);

            // Switching the feature off is what makes this a purge instead of a reset: the generation
            // below would otherwise create the whole population again, right after it was deleted.
            var wasEnabled = configuration.Enabled;
            var wasPurge = configuration.PurgeBots;
            var wasReset = configuration.ResetBots;
            configuration.Enabled = false;
            configuration.PurgeBots = false;
            configuration.ResetBots = false;
            if (!await this.PersistConfigurationAsync(gameContext, configuration, logger).ConfigureAwait(false))
            {
                configuration.Enabled = wasEnabled;
                configuration.PurgeBots = wasPurge;
                configuration.ResetBots = wasReset;
                state.NextRunUtc = this._timeProvider.GetUtcNow().UtcDateTime + MaintenanceInterval;
                return;
            }

            logger.LogInformation(
                "Purge requested: deleted {Deleted} bot account(s) and switched the bot feature off.", deleted);
        }
        catch (Exception ex)
        {
            // The flag stays set, so the purge is retried - backed off, to not repeat it every second.
            state.NextRunUtc = this._timeProvider.GetUtcNow().UtcDateTime + MaintenanceInterval;
            logger.LogError(ex, "Failed to purge the bot population.");
        }
        finally
        {
            Interlocked.Exchange(ref state.StartupState, (int)StartupPhase.NotStarted);
        }
    }

    private async ValueTask SpawnPopulationAsync(
        GameContext gameContext,
        ServerState state,
        BotConfiguration configuration)
    {
        var logger = gameContext.LoggerFactory.CreateLogger(this.GetType().Name);
        using var scope = logger.BeginScope(gameContext);
        var generator = new BotGenerator(gameContext, logger);
        var partition = await BotServerPartition.CreateAsync(gameContext, configuration, logger).ConfigureAwait(false);
        state.Partition = partition;

        if (!await this.TryResetPopulationAsync(gameContext, state, configuration, generator, logger)
            .ConfigureAwait(false))
        {
            return;
        }

        if (partition.IsGenerator)
        {
            await EnsurePopulationAsync(configuration, generator, logger).ConfigureAwait(false);
        }

        var (started, total) = await SpawnPartitionAsync(gameContext, state, partition, configuration, logger)
            .ConfigureAwait(false);
        if (partition.IsGenerator)
        {
            started += await SpawnProofOfConceptAsync(gameContext, state, configuration, logger).ConfigureAwait(false);
        }

        logger.LogInformation("Bot feature started {Started} of {Total} bots.", started, total);
        try
        {
            await state.Manager.FormPartiesAsync(gameContext).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Failed to form bot parties.");
        }
    }

    private async ValueTask<bool> TryResetPopulationAsync(
        GameContext gameContext,
        ServerState state,
        BotConfiguration configuration,
        BotGenerator generator,
        ILogger logger)
    {
        if (!configuration.ResetBots)
        {
            return true;
        }

        if (state.Partition?.IsGenerator != true)
        {
            logger.LogInformation("Reset requested: another game server of the deployment carries it out.");
            return true;
        }

        try
        {
            var deleted = await generator.DeleteAllBotsAsync().ConfigureAwait(false);
            logger.LogInformation(
                "Reset requested: deleted {Deleted} bot account(s); {Requested} account(s) are generated again.",
                deleted,
                Math.Max(configuration.NumberOfAccounts, 0));

            // Persist the cleared flag so another restart does not repeat a successful reset.
            configuration.ResetBots = false;
            if (await this.PersistConfigurationAsync(gameContext, configuration, logger).ConfigureAwait(false))
            {
                return true;
            }
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Failed to reset the bot population.");
        }

        configuration.ResetBots = true;
        state.NextRunUtc = this._timeProvider.GetUtcNow().UtcDateTime + MaintenanceInterval;
        return false;
    }
}
