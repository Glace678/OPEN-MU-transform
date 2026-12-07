// <copyright file="BotFeaturePlugIn.Maintenance.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Maintain the running bot population.
// Entry: Periodic bot maintenance.
// Collaborators: BotManager, BotGenerator and the scheduler clock.
// Invariant: At most one maintenance pass per server.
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

/// <summary>Maintain the running bot population.</summary>
public partial class BotFeaturePlugIn
{
    private static (string Login, byte Slot)? ChooseOfflineBot(
        ServerState state,
        BotServerPartition partition,
        int charactersPerAccount)
    {
        // The maintenance pass exclusively owns this scratch list. Preserve account/slot draw order.
        var candidates = state.OfflineCandidates;
        candidates.Clear();
        try
        {
            for (var index = partition.FirstAccount; index < partition.FirstAccount + partition.AccountCount; index++)
            {
                AddOfflineSlots(state, candidates, BotGenerator.GetLoginName(index), charactersPerAccount);
            }

            return candidates.Count > 0 ? candidates[Rand.NextInt(0, candidates.Count)] : null;
        }
        finally
        {
            candidates.Clear();
        }
    }

    private static void AddOfflineSlots(
        ServerState state,
        List<(string Login, byte Slot)> candidates,
        string login,
        int charactersPerAccount)
    {
        for (byte slot = 0; slot < charactersPerAccount; slot++)
        {
            if (!state.Manager.IsActive(login, slot))
            {
                candidates.Add((login, slot));
            }
        }
    }

    /// <summary>
    /// Runs the periodic post-spawn maintenance: the presence rotation (one bot in or out per pass, so
    /// the population ebbs and flows smoothly over the day) and an hourly party re-formation which
    /// groups bots that lost or never had a party (e.g. after rotating back in).
    /// </summary>
    private async ValueTask RunMaintenanceAsync(GameContext gameContext, ServerState state)
    {
        if (this._timeProvider.GetUtcNow().UtcDateTime < state.NextMaintenanceUtc)
        {
            return;
        }

        // The engine fires the periodic tasks every second WITHOUT awaiting the previous run, so a pass
        // which takes longer than its interval (spawning a bot loads a whole account from the database)
        // would otherwise overlap with itself: two passes restarting the same bot, rotating the presence
        // twice, forming parties in parallel. One pass at a time - like the startup below.
        if (Interlocked.CompareExchange(ref state.MaintenanceRunning, 1, 0) != 0)
        {
            return;
        }

        var logger = gameContext.LoggerFactory.CreateLogger(this.GetType().Name);
        try
        {
            state.NextMaintenanceUtc = this._timeProvider.GetUtcNow().UtcDateTime + MaintenanceInterval;

            var configuration = this.Configuration;
            if (configuration?.Enabled != true)
            {
                return;
            }

            await this.RespawnPendingAsync(gameContext, state).ConfigureAwait(false);
            await this.RestartFaultedBotsAsync(gameContext, state, logger).ConfigureAwait(false);
            await this.EvolveDueMastersAsync(gameContext, state, logger).ConfigureAwait(false);

            if (configuration.PresenceRotation)
            {
                await this.RotatePresenceAsync(gameContext, state, configuration, logger).ConfigureAwait(false);
            }

            if (this._timeProvider.GetUtcNow().UtcDateTime >= state.NextPartyReformUtc)
            {
                state.NextPartyReformUtc = this._timeProvider.GetUtcNow().UtcDateTime + PartyReformInterval;
                await state.Manager.FormPartiesAsync(gameContext).ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Bot maintenance failed.");
        }
        finally
        {
            Interlocked.Exchange(ref state.MaintenanceRunning, 0);
        }
    }

    /// <summary>
    /// Restarts bots whose AI keeps throwing (see <see cref="BotPlayer.AwaitsFaultRestart"/>). The
    /// engine's attribute system is not thread-safe, and a lost race can corrupt a character's attribute
    /// graph for good: the bot stops playing and every following tick throws the same exception, up to a
    /// flood of them per second. A fresh login rebuilds the graph and heals it - the same thing a player
    /// would do, and the only cure available from outside the engine. Runs from the maintenance pass,
    /// which is the only place allowed to restart a bot.
    /// </summary>
    private async ValueTask RestartFaultedBotsAsync(GameContext gameContext, ServerState state, ILogger logger)
    {
        foreach (var bot in state.Manager.Bots)
        {
            if (!bot.AwaitsFaultRestart)
            {
                continue;
            }

            var loginName = bot.Account?.LoginName;
            var characterSlot = bot.SelectedCharacter?.CharacterSlot;
            bot.AwaitsFaultRestart = false;
            try
            {
                if (!await state.Manager.RestartBotAsync(gameContext, bot).ConfigureAwait(false)
                    && loginName is not null
                    && characterSlot is { } slot)
                {
                    state.PendingRespawns.Enqueue((loginName, slot));
                }
            }
            catch (Exception ex)
            {
                logger.LogError(ex, "Failed to restart the faulted bot '{Name}'.", bot.Name);
            }
        }
    }

    /// <summary>
    /// Evolves bots which reached the game's maximum level into their master class (see
    /// <see cref="BotMasterHandler"/> for the rules, including the iron rule of reset servers).
    /// Runs from the maintenance pass - outside the bot's own AI tick - because the evolved bot is
    /// restarted right away (see <see cref="BotManager.RestartBotAsync"/>), which must not happen
    /// from within one of its own timer callbacks.
    /// </summary>
    private async ValueTask EvolveDueMastersAsync(GameContext gameContext, ServerState state, ILogger logger)
    {
        foreach (var bot in state.Manager.Bots)
        {
            // Not while it hunts with a human (the restart would desert the group), sits in an NPC
            // dialog or lies dead - like a due reset, the evolution simply happens on a later pass.
            if (BotPartyHandler.HasHumanCompanion(bot)
                || bot.PlayerState.CurrentState != PlayerState.EnteredWorld
                || !bot.IsAlive)
            {
                continue;
            }

            if (bot.AwaitsMasterRestart)
            {
                await this.RestartEvolvedBotAsync(gameContext, state, bot, logger).ConfigureAwait(false);
                continue;
            }

            if (BotMasterHandler.IsMasterEvolutionDue(bot))
            {
                // The class change and its save go through the bot's own tick, like every other
                // bot-initiated mutation (see OfflinePlayer.PendingBotActions): running them from the
                // maintenance pass would write the character through the same persistence context the
                // combat tick is using at that very moment. The restart follows on the next pass -
                // it must NOT happen from within one of the bot's own timer callbacks.
                bot.PendingBotActions.Enqueue(async () =>
                {
                    if (await BotMasterHandler.TryEvolveAsync(bot).ConfigureAwait(false))
                    {
                        bot.AwaitsMasterRestart = true;
                    }
                });
            }
        }
    }

    /// <summary>
    /// Gives the freshly evolved bot the "relog" it needs: the master class's base attributes (master
    /// experience rate, master points per level) and the master level stat are only mounted when a
    /// character enters the world (see <see cref="BotManager.RestartBotAsync"/>).
    /// </summary>
    private async ValueTask RestartEvolvedBotAsync(
        GameContext gameContext,
        ServerState state,
        BotPlayer bot,
        ILogger logger)
    {
        // Captured before the restart - the disposed bot loses its account and character.
        var loginName = bot.Account?.LoginName;
        var characterSlot = bot.SelectedCharacter?.CharacterSlot;
        bot.AwaitsMasterRestart = false;
        try
        {
            if (!await state.Manager.RestartBotAsync(gameContext, bot).ConfigureAwait(false)
                && loginName is not null
                && characterSlot is { } slot)
            {
                // The evolution is persisted; only the presence is at risk. RespawnPendingAsync
                // drops the entry when the bot is (still or again) online, so a kept-alive old
                // instance or a rotation comeback doesn't get doubled.
                logger.LogWarning(
                    "Evolved bot '{Name}' could not be respawned right away; retrying on the next pass.", bot.Name);
                state.PendingRespawns.Enqueue((loginName, slot));
            }
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Failed to restart bot '{Name}' after its master evolution.", bot.Name);
        }
    }

    /// <summary>
    /// Retries bringing back bots whose respawn after the master evolution failed.
    /// </summary>
    private async ValueTask RespawnPendingAsync(GameContext gameContext, ServerState state)
    {
        var count = state.PendingRespawns.Count;
        for (var i = 0; i < count && state.PendingRespawns.TryDequeue(out var entry); i++)
        {
            if (state.Manager.IsActive(entry.Login, entry.Slot))
            {
                continue;
            }

            if (!await state.Manager.SpawnBotAsync(gameContext, entry.Login, entry.Slot).ConfigureAwait(false))
            {
                state.PendingRespawns.Enqueue(entry);
            }
        }
    }

    /// <summary>
    /// Rotates the presence of the bots THIS server animates (see <see cref="BotServerPartition"/>):
    /// each server keeps the daily curve within its own share of the population.
    /// </summary>
    private async ValueTask RotatePresenceAsync(
        GameContext gameContext,
        ServerState state,
        BotConfiguration configuration,
        ILogger logger)
    {
        if (state.Partition is not { AccountCount: > 0 } partition)
        {
            return;
        }

        var charactersPerAccount = configuration.GetEffectiveCharactersPerAccount();
        var totalPopulation = partition.AccountCount * charactersPerAccount;
        if (totalPopulation <= 0)
        {
            return;
        }

        var minShare = Math.Clamp(configuration.MinOnlineSharePercent, 0, 100) / 100.0;

        // Local wall-clock time on purpose (the rest of the class uses UtcNow for durations): this curve
        // models human presence - fewest in the early morning, most in the evening - so it has to follow
        // the players' day, which is the host's local time, not UTC. On a UTC-configured host the two
        // coincide; on a host set to the player base's zone, local time keeps the peak in their evening.
        var activity = ActivityByHour[this._timeProvider.GetLocalNow().Hour];
        var targetOnline = (int)Math.Round(totalPopulation * (minShare + ((1.0 - minShare) * activity)));
        var online = state.Manager.Bots.Count;

        if (online < targetOnline)
        {
            var candidate = ChooseOfflineBot(state, partition, charactersPerAccount);
            if (candidate is { } offline
                && await state.Manager.SpawnBotAsync(gameContext, offline.Login, offline.Slot).ConfigureAwait(false))
            {
                logger.LogDebug(
                    "Bot presence rotation: +1 (online {Online}/{Target} of {Total}).",
                    online + 1,
                    targetOnline,
                    totalPopulation);
            }
        }
        else if (online > targetOnline)
        {
            var stopped = await state.Manager.StopRandomBotAsync().ConfigureAwait(false);
            if (stopped is not null)
            {
                logger.LogDebug(
                    "Bot presence rotation: -1 '{Name}' (online {Online}/{Target} of {Total}).",
                    stopped,
                    online - 1,
                    targetOnline,
                    totalPopulation);
            }
        }
    }
}
