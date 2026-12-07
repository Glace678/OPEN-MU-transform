// <copyright file="CastleSiegePlugIn.Phases.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.CastleSiege;

using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.PlugIns;

// Phases operations for one runtime; lifecycle and persistence ownership stay with the context.
public partial class CastleSiegePlugIn
{
    private async ValueTask AdvanceExpiredStatesAsync(CastleSiegeContext context, DateTime utcNow, ILogger logger)
    {
        var maximumTransitions = context.Schedule.Count + 1;
        for (var transition = 0; context.StateEndTimeUtc <= utcNow && transition < maximumTransitions; transition++)
        {
            var nextState = context.Schedule.GetNextState(context.CurrentState);
            var nextPeriod = context.Schedule.CreatePeriod(nextState, context.StateEndTimeUtc);
            await this.ChangeStateAsync(context, nextPeriod, logger).ConfigureAwait(false);
        }
    }

    private async ValueTask ChangeStateAsync(CastleSiegeContext context, CastleSiegeStatePeriod period, ILogger logger)
    {
        var previousState = context.CurrentState;
        if (previousState == CastleSiegeState.Start)
        {
            await CastleSiegeParticipantTracker.TrackAsync(context, period.StartUtc).ConfigureAwait(false);
        }

        await this.OnExitStateAsync().ConfigureAwait(false);

        context.SetPeriod(period);
        this.ConfigureNotifications(context, period.StartUtc);
        await this.OnEnterStateAsync(context, false).ConfigureAwait(false);
        if (period.State != CastleSiegeState.End)
        {
            await context.SaveOwnerAsync().ConfigureAwait(false);
        }

        await this.BroadcastStateUpdateAsync(context).ConfigureAwait(false);

        logger.LogInformation(
            "Castle Siege changed from state {previousState} to {state}; the state ends at {stateEndUtc}.",
            previousState,
            context.CurrentState,
            context.StateEndTimeUtc);

        if (period.State == CastleSiegeState.EndCycle)
        {
            var registrationPeriod = context.Schedule.CreateEarlyStartPeriod(
                CastleSiegeState.RegisterGuild, period.StartUtc);
            await this.ChangeStateAsync(context, registrationPeriod, logger).ConfigureAwait(false);
        }
    }

    private async ValueTask OnEnterStateAsync(CastleSiegeContext context, bool isStartup)
    {
        switch (context.CurrentState)
        {
            case CastleSiegeState.Idle1:
            case CastleSiegeState.Idle2:
            case CastleSiegeState.Idle3:
                break;
            case CastleSiegeState.RegisterGuild:
                if (!isStartup)
                {
                    await context.LoadAsync().ConfigureAwait(false);
                }

                await this.SendStateNotificationAsync(context).ConfigureAwait(false);
                break;
            case CastleSiegeState.RegisterMark:
                await this.SendStateNotificationAsync(context).ConfigureAwait(false);
                break;
            case CastleSiegeState.Notify:
                await CastleSiegeGuildSelector.SelectGuildsAsync(context).ConfigureAwait(false);
                await this.SendStateNotificationAsync(context).ConfigureAwait(false);
                break;
            case CastleSiegeState.Ready:
                await this.PrepareBattleAsync(context).ConfigureAwait(false);
                break;
            case CastleSiegeState.Start:
                await this.StartBattleAsync(context, isStartup).ConfigureAwait(false);
                break;
            case CastleSiegeState.End:
                await this.SettleBattleAsync(context, isStartup).ConfigureAwait(false);
                break;
            case CastleSiegeState.EndCycle:
                await context.ClearRegistrationsAsync().ConfigureAwait(false);
                context.FinalGuildList.Clear();
                await context.SaveFinalGuildListAsync().ConfigureAwait(false);
                await context.SetPlayerJoinSideAsync().ConfigureAwait(false);
                context.ClearPlayerJoinSides();
                context.ParticipantTracking.Clear();
                context.RewardedParticipantIds.Clear();
                context.ScoredGuildIds.Clear();
                await context.NpcController.DespawnAllAsync().ConfigureAwait(false);
                context.MiddleOwnerGuildId = null;
                context.CrownUser = null;
                context.PreviousCrownUser = null;
                Array.Clear(context.SwitchUsers);
                context.CrownAccumulatedTime = TimeSpan.Zero;
                context.IsCrownAvailable = false;
                context.LastCrownUpdateUtc = DateTime.MinValue;
                context.LastBroadcastSwitchInfos.Clear();
                context.LastBroadcastCrownAvailability = null;
                context.NextParticipantUpdateUtc = DateTime.MaxValue;
                break;
        }

        context.NextNpcSaveUtc = this._timeProvider.GetUtcNow().UtcDateTime + NpcSaveInterval;
    }

    private async ValueTask PrepareBattleAsync(CastleSiegeContext context)
    {
        if (context.FinalGuildList.IsEmpty)
        {
            await CastleSiegeGuildSelector.SelectGuildsAsync(context).ConfigureAwait(false);
        }

        await context.NpcController.PrepareAsync().ConfigureAwait(false);
        await context.NpcController.CloseGatesAsync().ConfigureAwait(false);
        await context.SetPlayerJoinSideAsync().ConfigureAwait(false);
    }

    private async ValueTask StartBattleAsync(CastleSiegeContext context, bool isStartup)
    {
        if (context.FinalGuildList.IsEmpty)
        {
            await CastleSiegeGuildSelector.SelectGuildsAsync(context).ConfigureAwait(false);
        }

        if (!isStartup)
        {
            context.ParticipantTracking.Clear();
            context.RewardedParticipantIds.Clear();
            context.ScoredGuildIds.Clear();
        }

        context.CrownUser = null;
        context.PreviousCrownUser = null;
        Array.Clear(context.SwitchUsers);
        context.CrownAccumulatedTime = TimeSpan.Zero;
        context.IsCrownAvailable = false;
        context.LastBroadcastSwitchInfos.Clear();
        context.LastBroadcastCrownAvailability = null;
        await context.NpcController.PrepareAsync().ConfigureAwait(false);
        await context.NpcController.CloseGatesAsync().ConfigureAwait(false);
        await context.NpcController.SpawnMachinesAsync().ConfigureAwait(false);
        await context.SetPlayerJoinSideAsync().ConfigureAwait(false);
        var utcNow = this._timeProvider.GetUtcNow().UtcDateTime;
        context.LastCrownUpdateUtc = utcNow;
        await CastleSiegeParticipantTracker.TrackAsync(context, utcNow).ConfigureAwait(false);
        context.NextParticipantUpdateUtc = utcNow + ParticipantUpdateInterval;
    }

    private async ValueTask SettleBattleAsync(CastleSiegeContext context, bool isStartup)
    {
        await CastleSiegeCrownMechanics.CheckResultAsync(context).ConfigureAwait(false);
        if (!isStartup)
        {
            await CastleSiegeParticipantTracker.AwardRewardsAsync(context).ConfigureAwait(false);
            context.ParticipantTracking.Clear();
        }

        await context.SaveNpcStatesAsync().ConfigureAwait(false);
        await context.NpcController.DespawnMachinesAsync().ConfigureAwait(false);
    }

    private ValueTask OnExitStateAsync() => ValueTask.CompletedTask;
}
