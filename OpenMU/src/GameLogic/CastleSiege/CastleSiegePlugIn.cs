// <copyright file="CastleSiegePlugIn.cs" company="MUnique">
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

/// <summary>
/// Drives the weekly Castle Siege state cycle.
/// </summary>
[PlugIn]
[Display(
    Name = nameof(PlugInResources.CastleSiegePlugIn_Name),
    Description = nameof(PlugInResources.CastleSiegePlugIn_Description),
    ResourceType = typeof(PlugInResources))]
[Guid("B7F62FA9-59E6-49E9-B499-0358A14957CF")]
public partial class CastleSiegePlugIn
    : IPeriodicTaskPlugIn,
        IObjectAddedToMapPlugIn,
        IObjectRemovedFromMapPlugIn,
        IPlayerStateChangedPlugIn,
        IDisposable
{
    private static readonly TimeSpan EconomySaveInterval = TimeSpan.FromSeconds(30);
    private static readonly TimeSpan NpcSaveInterval = TimeSpan.FromMinutes(2);
    private static readonly TimeSpan ParticipantUpdateInterval = TimeSpan.FromSeconds(5);

    private readonly ConditionalWeakTable<IGameContext, CastleSiegeContext> _contexts = new();
    private readonly TimeProvider _timeProvider;

    private int _forceRequestVersion;
    private int _forcedState = (int)CastleSiegeState.Start;
    private int _isDisposed;

    /// <summary>
    /// Initializes a new instance of the <see cref="CastleSiegePlugIn"/> class.
    /// </summary>
    public CastleSiegePlugIn()
        : this(TimeProvider.System)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="CastleSiegePlugIn"/> class.
    /// </summary>
    /// <param name="timeProvider">The time provider.</param>
    [Microsoft.Extensions.DependencyInjection.ActivatorUtilitiesConstructor]
    public CastleSiegePlugIn(TimeProvider? timeProvider = null)
    {
        this._timeProvider = timeProvider ?? TimeProvider.System;
    }

    /// <inheritdoc />
    public ValueTask ExecuteTaskAsync(GameContext gameContext) => this.ExecuteTaskAsync((IGameContext)gameContext);

    /// <inheritdoc />
    public void ForceStart() => this.ForceState(CastleSiegeState.Start);

    /// <inheritdoc />
    public async ValueTask ObjectAddedToMapAsync(GameMap map, ILocateable addedObject)
    {
        if (addedObject is Player player
            && this.GetContext(player.GameContext) is { } context)
        {
            context.TrackPlayer(player, map);
            await this.SynchronizePlayerAsync(player, map, context).ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    public async ValueTask ObjectRemovedFromMapAsync(GameMap map, ILocateable removedObject)
    {
        if (removedObject is not Player player
            || this.GetContext(player.GameContext) is not { } context)
        {
            return;
        }

        context.UntrackPlayer(player);
        if (context.Configuration.CastleSiegeMapDefinition?.Number != map.Definition.Number)
        {
            return;
        }

        CastleSiegeParticipantTracker.StopTracking(
            context,
            player,
            this._timeProvider.GetUtcNow().UtcDateTime);
        await context.ClearPlayerJoinSideAsync(player).ConfigureAwait(false);
    }

    /// <inheritdoc />
    public async ValueTask PlayerStateChangedAsync(Player player, State previousState, State currentState)
    {
        if (currentState == PlayerState.EnteredWorld
            && player.CurrentMap is { } map
            && this.GetContext(player.GameContext) is { } context)
        {
            await this.SynchronizePlayerAsync(player, map, context).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Forces all Castle Siege contexts to enter a state on their next timer tick.
    /// </summary>
    /// <param name="state">The state to enter.</param>
    public void ForceState(CastleSiegeState state)
    {
        Volatile.Write(ref this._forcedState, (int)state);
        Interlocked.Increment(ref this._forceRequestVersion);
    }

    /// <summary>
    /// Gets the Castle Siege runtime context for a game context, if it has already been initialized.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    /// <returns>The Castle Siege context, or <see langword="null"/>.</returns>
    public CastleSiegeContext? GetContext(IGameContext gameContext)
    {
        return this._contexts.TryGetValue(gameContext, out var context)
            && !context.IsDisposed
            && context.IsInitialized
            ? context
            : null;
    }

    /// <inheritdoc />
    public void Dispose()
    {
        if (Interlocked.Exchange(ref this._isDisposed, 1) != 0)
        {
            return;
        }

        foreach (var (_, context) in this._contexts)
        {
            context.Dispose();
        }

        this._contexts.Clear();
    }

    /// <summary>
    /// Persists accumulated Castle Siege economy changes when the batch interval is due.
    /// </summary>
    /// <param name="context">The Castle Siege context.</param>
    /// <param name="utcNow">The current UTC time.</param>
    internal static async ValueTask PersistEconomyIfDueAsync(CastleSiegeContext context, DateTime utcNow)
    {
        if (!context.IsEconomyPersistencePending || context.NextEconomySaveUtc > utcNow)
        {
            return;
        }

        await context.SaveOwnerAsync().ConfigureAwait(false);
        context.NextEconomySaveUtc = utcNow + EconomySaveInterval;
    }

    /// <summary>
    /// Executes the periodic task against an abstract game context.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    internal async ValueTask ExecuteTaskAsync(IGameContext gameContext)
    {
        if (Volatile.Read(ref this._isDisposed) != 0
            || gameContext is AsyncDisposable { IsDisposing: true } or AsyncDisposable { IsDisposed: true })
        {
            return;
        }

        var configuration = gameContext.Configuration.CastleSiegeConfiguration;
        if (configuration is not { Enabled: true })
        {
            return;
        }

        var logger = gameContext.LoggerFactory.CreateLogger(this.GetType().Name);
        using var scope = logger.BeginScope(gameContext);
        CastleSiegeContext context;
        try
        {
            context = this._contexts.GetValue(
                gameContext,
                key => new CastleSiegeContext(key, configuration, this._timeProvider));
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "The Castle Siege context could not be created.");
            return;
        }

        if (context.IsDisposed)
        {
            return;
        }

        var acquired = false;
        try
        {
            acquired = await context.ExecutionLock.WaitAsync(0).ConfigureAwait(false);
        }
        catch (ObjectDisposedException)
        {
            return;
        }

        if (!acquired)
        {
            return;
        }

        try
        {
            var utcNow = this._timeProvider.GetUtcNow().UtcDateTime;
            if (!context.IsInitialized)
            {
                await context.InitializeAsync(utcNow).ConfigureAwait(false);
                context.NextEconomySaveUtc = utcNow + EconomySaveInterval;
                this.ConfigureNotifications(context, utcNow);
                await this.OnEnterStateAsync(context, true).ConfigureAwait(false);
                await CastleSiegeEconomyNotifier.BroadcastTaxRatesAsync(context).ConfigureAwait(false);
                await this.BroadcastStateUpdateAsync(context).ConfigureAwait(false);
                logger.LogInformation(
                    "Castle Siege initialized in state {state}; the state ends at {stateEndUtc}.",
                    context.CurrentState,
                    context.StateEndTimeUtc);
            }

            var forceRequestVersion = Volatile.Read(ref this._forceRequestVersion);
            if (context.LastForceRequestVersion != forceRequestVersion)
            {
                context.LastForceRequestVersion = forceRequestVersion;
                var forcedState = (CastleSiegeState)Volatile.Read(ref this._forcedState);
                await this.ChangeStateAsync(context, context.Schedule.CreatePeriod(forcedState, utcNow), logger)
                    .ConfigureAwait(false);
            }

            await this.AdvanceExpiredStatesAsync(context, utcNow, logger).ConfigureAwait(false);
            await this.OnTickAsync(context, utcNow).ConfigureAwait(false);
        }
        catch (ObjectDisposedException) when (context.IsDisposed)
        {
            // Context was disposed during server shutdown.
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Unexpected error while executing the Castle Siege state machine.");
        }
        finally
        {
            try
            {
                if (!context.IsDisposed)
                {
                    context.ExecutionLock.Release();
                }
            }
            catch (ObjectDisposedException)
            {
                // Disposed concurrently during shutdown.
            }
        }
    }

    /// <summary>
    /// Broadcasts a state update to players on the Castle Siege map.
    /// </summary>
    /// <param name="context">The Castle Siege context.</param>
    protected virtual ValueTask BroadcastStateUpdateAsync(CastleSiegeContext context) => ValueTask.CompletedTask;

    private static TimeSpan? GetNotificationInterval(CastleSiegeState state)
    {
        return state switch
        {
            CastleSiegeState.RegisterGuild or CastleSiegeState.RegisterMark or CastleSiegeState.Start
                => TimeSpan.FromMinutes(30),
            CastleSiegeState.Idle3 or CastleSiegeState.Notify => TimeSpan.FromMinutes(120),
            _ => null,
        };
    }

    private static DateTime GetNextInterval(DateTime stateStartUtc, DateTime utcNow, TimeSpan interval)
    {
        if (utcNow < stateStartUtc)
        {
            return stateStartUtc + interval;
        }

        var elapsedTicks = utcNow.Ticks - stateStartUtc.Ticks;
        var completedIntervals = elapsedTicks / interval.Ticks;
        return stateStartUtc.AddTicks((completedIntervals + 1) * interval.Ticks);
    }

    private async ValueTask SynchronizePlayerAsync(
        Player player,
        GameMap map,
        CastleSiegeContext context)
    {
        await CastleSiegeEconomyNotifier.SynchronizePlayerAsync(context, player).ConfigureAwait(false);
        if (context.CurrentState is not (CastleSiegeState.Ready or CastleSiegeState.Start)
            || context.Configuration.CastleSiegeMapDefinition?.Number != map.Definition.Number)
        {
            return;
        }

        await context.NpcController.SynchronizePlayerAsync(player).ConfigureAwait(false);
        if (context.CurrentState is CastleSiegeState.Ready or CastleSiegeState.Start
            && context.Configuration.CastleSiegeMapDefinition?.Number == player.CurrentMap?.Definition.Number)
        {
            await context.SynchronizePlayerJoinSideAsync(player).ConfigureAwait(false);
            CastleSiegeParticipantTracker.StartTracking(
                context,
                player,
                this._timeProvider.GetUtcNow().UtcDateTime);
            if (context.CurrentState == CastleSiegeState.Start)
            {
                await CastleSiegeSwitchMechanics.SynchronizePlayerAsync(context, player).ConfigureAwait(false);
            }
        }
    }

    private void ConfigureNotifications(CastleSiegeContext context, DateTime utcNow)
    {
        context.NextNotificationUtc = GetNotificationInterval(context.CurrentState) is { } interval
            ? GetNextInterval(context.StateStartTimeUtc, utcNow, interval)
            : DateTime.MaxValue;
        context.SentReadyCountdownMinutes.Clear();
    }

    private async ValueTask OnTickAsync(CastleSiegeContext context, DateTime utcNow)
    {
        await PersistEconomyIfDueAsync(context, utcNow).ConfigureAwait(false);

        if (context.NextNotificationUtc <= utcNow)
        {
            await this.SendStateNotificationAsync(context).ConfigureAwait(false);
            if (GetNotificationInterval(context.CurrentState) is { } interval)
            {
                context.NextNotificationUtc = GetNextInterval(context.StateStartTimeUtc, utcNow, interval);
            }
        }

        if (context.CurrentState == CastleSiegeState.Ready)
        {
            await this.SendReadyCountdownIfDueAsync(context, utcNow).ConfigureAwait(false);
        }

        if (context.CurrentState == CastleSiegeState.Start
            && context.NextParticipantUpdateUtc <= utcNow)
        {
            await context.SetPlayerJoinSideAsync().ConfigureAwait(false);
            await CastleSiegeParticipantTracker
                .TrackAsync(context, utcNow)
                .ConfigureAwait(false);
            context.NextParticipantUpdateUtc = GetNextInterval(
                context.StateStartTimeUtc,
                utcNow,
                ParticipantUpdateInterval);
        }

        if (context.CurrentState == CastleSiegeState.Start)
        {
            await CastleSiegeSwitchMechanics.SendSwitchInfoAsync(context).ConfigureAwait(false);
            await CastleSiegeCrownMechanics.CheckMiddleWinnerAsync(context, utcNow).ConfigureAwait(false);
        }

        if (!context.IsEventRunning && context.NextNpcSaveUtc <= utcNow)
        {
            await context.SaveNpcStatesAsync().ConfigureAwait(false);
            context.NextNpcSaveUtc = utcNow + NpcSaveInterval;
        }
    }

    private async ValueTask SendReadyCountdownIfDueAsync(CastleSiegeContext context, DateTime utcNow)
    {
        var remaining = context.GetRemainingTime(utcNow);
        if (remaining <= TimeSpan.Zero)
        {
            return;
        }

        var remainingMinutes = (int)Math.Ceiling(remaining.TotalMinutes);
        if (remainingMinutes != 30 && remainingMinutes is not (>= 1 and <= 5))
        {
            return;
        }

        if (context.SentReadyCountdownMinutes.Add(remainingMinutes))
        {
            await context.GameContext.ShowGlobalLocalizedMessageAsync(
                MessageType.GoldenCenter,
                "CastleSiegeStartsInFormat",
                remainingMinutes).ConfigureAwait(false);
        }
    }

    private ValueTask SendStateNotificationAsync(CastleSiegeContext context)
    {
        var messageKey = context.CurrentState switch
        {
            CastleSiegeState.RegisterGuild => "CastleSiegeGuildRegistrationOpen",
            CastleSiegeState.RegisterMark => "CastleSiegeMarkRegistrationOpen",
            CastleSiegeState.Idle3 or CastleSiegeState.Notify => "CastleSiegePreparationsInProgress",
            CastleSiegeState.Start => "CastleSiegeInProgress",
            _ => string.Empty,
        };

        return string.IsNullOrEmpty(messageKey)
            ? ValueTask.CompletedTask
            : context.GameContext.ShowGlobalLocalizedMessageAsync(MessageType.GoldenCenter, messageKey);
    }
}
