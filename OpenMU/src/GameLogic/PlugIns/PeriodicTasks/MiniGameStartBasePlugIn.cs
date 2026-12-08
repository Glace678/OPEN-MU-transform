// <copyright file="MiniGameStartBasePlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlugIns.PeriodicTasks;

using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// This base plugin allows you to implement mini game starts.
/// </summary>
/// <typeparam name="TConfiguration">Implementation of the mini game configuration class.</typeparam>
/// <typeparam name="TGameState">Implementation of the mini game state class.</typeparam>
public abstract class MiniGameStartBasePlugIn<TConfiguration, TGameState>
    : PeriodicTaskBasePlugIn<TConfiguration, TGameState>,
        ISupportDefaultCustomConfiguration,
        IPeriodicMiniGameStartPlugIn
    where TConfiguration : MiniGameStartConfiguration
    where TGameState : PeriodicTaskGameServerState
{
    private readonly ConditionalWeakTable<TGameState, NotificationSession> _notifications = new();

    /// <inheritdoc />
    public abstract MiniGameType Key { get; }

    /// <summary>
    /// Gets the UTC clock used to report the countdown and drive entrance delays.
    /// </summary>
    internal TimeProvider Clock { get; init; } = TimeProvider.System;

    /// <inheritdoc />
    public abstract object CreateDefaultConfig();

    /// <inheritdoc />
    public async ValueTask<TimeSpan?> GetDurationUntilNextStartAsync(
        IGameContext gameContext,
        MiniGameDefinition miniGameDefinition)
    {
        var state = this.GetStateByGameContext(gameContext);
        if (state.State == PeriodicTaskState.Prepared)
        {
            return this.Configuration?.PreStartMessageDelay;
        }

        if (state.State == PeriodicTaskState.Started
            && await state.Context.GetMiniGameAsync(miniGameDefinition, null!).ConfigureAwait(false)
                is { State: MiniGameState.Open })
        {
            return TimeSpan.Zero;
        }

        var timeNow = TimeOnly.FromDateTime(this.Clock.GetUtcNow().UtcDateTime);

        // TimeOnly subtraction wraps across midnight and gives zero at an exact match.
        // Using nullable durations makes an empty timetable return no countdown.
        return this.Configuration?.Timetable.Select(start => (TimeSpan?)(start - timeNow)).Min();
    }

    /// <inheritdoc />
    public async ValueTask<MiniGameContext?> GetMiniGameContextAsync(
        IGameContext gameContext,
        MiniGameDefinition miniGameDefinition)
    {
        var state = this.GetStateByGameContext(gameContext);
        if (state.State == PeriodicTaskState.Started)
        {
            return await state.Context.GetMiniGameAsync(miniGameDefinition, null!).ConfigureAwait(false);
        }

        return null;
    }

    /// <inheritdoc />
    protected override ValueTask OnPrepareEventAsync(TGameState state)
    {
        return ValueTask.CompletedTask;
    }

    /// <inheritdoc />
    protected override ValueTask OnPreparedAsync(TGameState state)
    {
        return ValueTask.CompletedTask;
    }

    /// <inheritdoc />
    protected override async ValueTask OnStartedAsync(TGameState state)
    {
        var miniGameDefinitions = state.Context.Configuration.MiniGameDefinitions
            .Where(d => d.Type == this.Key && d.MapCreationPolicy == MiniGameMapCreationPolicy.Shared);

        var enterDuration = TimeSpan.Zero;
        foreach (var miniGameDefinition in miniGameDefinitions)
        {
            _ = await state.Context.GetMiniGameAsync(miniGameDefinition, null!).ConfigureAwait(false);
            enterDuration = miniGameDefinition.EnterDuration;
        }

        var session = this._notifications.GetOrCreateValue(state);
        var token = session.Reset();
        _ = this.SendOpenedNotificationsAsync(state, enterDuration, session, token);
    }

    /// <inheritdoc />
    protected override ValueTask OnFinishedAsync(TGameState state)
    {
        if (this._notifications.TryGetValue(state, out var session))
        {
            session.Cancel();
        }

        return ValueTask.CompletedTask;
    }

    private static bool IsContextStopping(IGameContext context)
        => context is AsyncDisposable { IsDisposing: true } or AsyncDisposable { IsDisposed: true };

    private async Task SendOpenedNotificationsAsync(
        TGameState state,
        TimeSpan enterDuration,
        NotificationSession session,
        CancellationToken cancellationToken)
    {
        try
        {
            if (enterDuration <= TimeSpan.Zero || cancellationToken.IsCancellationRequested)
            {
                return;
            }

            for (var remainingMinutes = (int)enterDuration.TotalMinutes; remainingMinutes > 0; remainingMinutes--)
            {
                if (cancellationToken.IsCancellationRequested || IsContextStopping(state.Context))
                {
                    return;
                }

                if (this.Configuration?.EntranceOpenedMessage is { })
                {
                    await state.Context.ShowGlobalLocalizedMessageAsync(
                        MessageType.GoldenCenter,
                        "MiniGameEntranceOpenMinutesFormat",
                        remainingMinutes).ConfigureAwait(false);
                }

                await Task.Delay(TimeSpan.FromMinutes(1), this.Clock, cancellationToken).ConfigureAwait(false);
            }

            var remainingSeconds = TimeSpan.FromSeconds(enterDuration.Seconds);
            if (remainingSeconds > TimeSpan.Zero)
            {
                await Task.Delay(remainingSeconds, this.Clock, cancellationToken).ConfigureAwait(false);
            }

            if (!cancellationToken.IsCancellationRequested
                && !IsContextStopping(state.Context)
                && this.Configuration?.EntranceClosedMessage is { })
            {
                await state.Context.ShowGlobalLocalizedMessageAsync(
                    MessageType.GoldenCenter,
                    "MiniGameEntranceClosed").ConfigureAwait(false);
            }
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
            // Event finished or server shutting down.
        }
        catch (ObjectDisposedException)
        {
            // Game context was disposed during shutdown.
        }
        catch (Exception ex)
        {
            state.Context.LoggerFactory.CreateLogger<MiniGameStartBasePlugIn<TConfiguration, TGameState>>()
                .LogError(ex, "Error when sending the notifications");
        }
        finally
        {
            session.Complete(cancellationToken);
        }
    }

    private sealed class NotificationSession
    {
        private readonly object _sync = new();
        private CancellationTokenSource? _cts;

        public CancellationToken Reset()
        {
            CancellationTokenSource? previous;
            CancellationToken token;
            lock (this._sync)
            {
                previous = this._cts;
                this._cts = new CancellationTokenSource();
                token = this._cts.Token;
            }

            CancelAndDispose(previous);
            return token;
        }

        public void Cancel()
        {
            CancellationTokenSource? previous;
            lock (this._sync)
            {
                previous = this._cts;
                this._cts = null;
            }

            CancelAndDispose(previous);
        }

        public void Complete(CancellationToken token)
        {
            CancellationTokenSource? completed = null;
            lock (this._sync)
            {
                if (this._cts is { } current && current.Token == token)
                {
                    completed = current;
                    this._cts = null;
                }
            }

            completed?.Dispose();
        }

        private static void CancelAndDispose(CancellationTokenSource? cts)
        {
            if (cts is null)
            {
                return;
            }

            try
            {
                cts.Cancel();
            }
            catch (ObjectDisposedException)
            {
                // Already disposed.
            }
            finally
            {
                cts.Dispose();
            }
        }
    }
}
