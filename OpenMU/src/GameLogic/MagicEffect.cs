// <copyright file="MagicEffect.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// A magic effect, usually given by an applied skill or consumed item.
/// </summary>
public class MagicEffect : AsyncDisposable
{
    private readonly ITimer _finishTimer;
    private readonly ITimer? _periodicTimer;
    private readonly TimeProvider _clock;
    private readonly TimeSpan _periodicTickInterval;
    private readonly object _timerGate = new();
    private long _durationTicks;
    private long _lastReset;
    private int _isPeriodicTickRunning;
    private bool _started;
    private bool _expiring;
    private bool _timersDisposed;

    /// <summary>
    /// Initializes a new instance of the <see cref="MagicEffect"/> class.
    /// </summary>
    /// <param name="powerUp">The power up.</param>
    /// <param name="definition">The definition.</param>
    /// <param name="duration">The duration.</param>
    public MagicEffect(IElement powerUp, MagicEffectDefinition definition, TimeSpan duration)
        : this(TimeProvider.System, powerUp, definition, duration, Timeout.InfiniteTimeSpan)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="MagicEffect"/> class.
    /// </summary>
    /// <param name="duration">The duration.</param>
    /// <param name="definition">The definition.</param>
    /// <param name="powerUps">The power ups.</param>
    public MagicEffect(TimeSpan duration, MagicEffectDefinition definition, params ElementWithTarget[] powerUps)
        : this(TimeProvider.System, duration, definition, Timeout.InfiniteTimeSpan, powerUps)
    {
    }

    /// <summary>Initializes a new instance of the <see cref="MagicEffect"/> class with a dormant timer.</summary>
    /// <param name="clock">The monotonic lifetime clock.</param>
    /// <param name="duration">The effect duration.</param>
    /// <param name="definition">The effect definition.</param>
    /// <param name="powerUps">The attribute contributions.</param>
    internal MagicEffect(
        TimeProvider clock,
        TimeSpan duration,
        MagicEffectDefinition definition,
        params ElementWithTarget[] powerUps)
        : this(clock, duration, definition, Timeout.InfiniteTimeSpan, powerUps)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="MagicEffect"/> class with a dormant lifetime and optional
    /// periodic tick timer.
    /// </summary>
    /// <param name="clock">The monotonic lifetime clock.</param>
    /// <param name="powerUp">The power up element.</param>
    /// <param name="definition">The effect definition.</param>
    /// <param name="duration">The effect duration.</param>
    /// <param name="periodicTickInterval">The periodic tick interval, or <see cref="Timeout.InfiniteTimeSpan"/>.</param>
    internal MagicEffect(
        TimeProvider clock,
        IElement powerUp,
        MagicEffectDefinition definition,
        TimeSpan duration,
        TimeSpan periodicTickInterval)
        : this(clock, duration, definition, periodicTickInterval, CreatePowerUpElements(powerUp, definition))
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="MagicEffect"/> class with a dormant lifetime and optional
    /// periodic tick timer.
    /// </summary>
    /// <param name="clock">The monotonic lifetime clock.</param>
    /// <param name="duration">The effect duration.</param>
    /// <param name="definition">The effect definition.</param>
    /// <param name="periodicTickInterval">The periodic tick interval, or <see cref="Timeout.InfiniteTimeSpan"/>.</param>
    /// <param name="powerUps">The attribute contributions.</param>
    internal MagicEffect(
        TimeProvider clock,
        TimeSpan duration,
        MagicEffectDefinition definition,
        TimeSpan periodicTickInterval,
        params ElementWithTarget[] powerUps)
    {
        this._clock = clock ?? TimeProvider.System;
        this.PowerUpElements = powerUps;
        this.Definition = definition;
        this.Duration = duration;
        this._periodicTickInterval = periodicTickInterval;
        // Registration and timeout subscription must precede the first possible callback.
        this._finishTimer = this._clock.CreateTimer(
            this.OnTimerTimeout, null, Timeout.InfiniteTimeSpan, Timeout.InfiniteTimeSpan);
        if (periodicTickInterval > TimeSpan.Zero && periodicTickInterval != Timeout.InfiniteTimeSpan)
        {
            this._periodicTimer = this._clock.CreateTimer(
                this.OnPeriodicTimerTick, null, Timeout.InfiniteTimeSpan, Timeout.InfiniteTimeSpan);
        }
    }

    /// <summary>
    /// Occurs when the effect has been timed out.
    /// </summary>
    public event AsyncEventHandler<MagicEffect>? EffectTimeOut;

    /// <summary>
    /// Gets the identifier of the effect.
    /// </summary>
    public short Id => this.Definition.Number;

    /// <summary>
    /// Gets or sets the duration of the effect.
    /// </summary>
    public TimeSpan Duration
    {
        get => TimeSpan.FromTicks(Interlocked.Read(ref this._durationTicks));
        set => Interlocked.Exchange(ref this._durationTicks, value.Ticks);
    }

    /// <summary>
    /// Gets the value.
    /// </summary>
    public float Value
    {
        get
        {
            if (!this.PowerUpElements.Any())
            {
                return 0;
            }

            return this.PowerUpElements.First().Element.Value;
        }
    }

    /// <summary>
    /// Gets or sets the power up elements.
    /// </summary>
    public IEnumerable<ElementWithTarget> PowerUpElements { get; set; }

    /// <summary>
    /// Gets the definition.
    /// </summary>
    public MagicEffectDefinition Definition { get; }

    /// <summary>
    /// Gets or sets the logger used to report unhandled timer callback errors.
    /// </summary>
    internal ILogger? Logger { get; set; }

    internal bool IsExpiring
    {
        get
        {
            lock (this._timerGate)
            {
                return this._expiring || this.IsDisposed || this.IsDisposing;
            }
        }
    }

    private bool CanRunPeriodicTick()
    {
        lock (this._timerGate)
        {
            if (this._expiring || this.IsDisposed || this.IsDisposing || !this._started)
            {
                return false;
            }

            if (this.Duration != Timeout.InfiniteTimeSpan
                && this._clock.GetElapsedTime(this._lastReset) >= this.Duration)
            {
                return false;
            }

            return true;
        }
    }

    /// <summary>
    /// Resets the timer.
    /// </summary>
    public void ResetTimer() => this.TryRefresh(this.Duration);

    /// <summary>Arms the effect after list registration and timeout subscription.</summary>
    /// <returns>Whether registration may retain ownership.</returns>
    internal bool StartTimer() => this.ArmTimer(this.Duration, start: true);

    /// <summary>Moves the deadline only while this effect still owns its lifetime.</summary>
    /// <param name="duration">The replacement duration.</param>
    /// <returns>Whether this effect accepted the refresh.</returns>
    internal bool TryRefresh(TimeSpan duration) => this.ArmTimer(duration, start: false);

    /// <summary>
    /// Executes a single periodic tick while this effect is active and not expiring.
    /// </summary>
    /// <returns>A task representing the asynchronous tick operation.</returns>
    protected virtual ValueTask OnPeriodicTickAsync() => ValueTask.CompletedTask;

    /// <summary>
    /// Handles an unhandled exception thrown during a periodic tick.
    /// </summary>
    /// <param name="exception">The exception thrown during the tick.</param>
    protected virtual void OnPeriodicTickError(Exception exception)
    {
        if (this.Logger is { } logger)
        {
            logger.LogError(exception, "Unhandled error during periodic tick of magic effect {EffectId}", this.Id);
        }
        else
        {
            Trace.TraceError("Unhandled error during periodic tick of magic effect {0}: {1}", this.Id, exception);
        }
    }

    /// <inheritdoc/>
    protected override async ValueTask DisposeAsyncCore()
    {
        if (this.TryClaimTimersForDisposal(out var periodicTimer, out var finishTimer))
        {
            if (periodicTimer is not null)
            {
                await periodicTimer.DisposeAsync().ConfigureAwait(false);
            }

            if (finishTimer is not null)
            {
                await finishTimer.DisposeAsync().ConfigureAwait(false);
            }
        }

        await this.OnEffectTimeOutAsync().ConfigureAwait(false);
        this.EffectTimeOut = null;

        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    /// <inheritdoc/>
    protected override void Dispose(bool disposing)
    {
        if (disposing && this.TryClaimTimersForDisposal(out var periodicTimer, out var finishTimer))
        {
            periodicTimer?.Dispose();
            finishTimer?.Dispose();
        }

        base.Dispose(disposing);
    }

    private static ElementWithTarget[] CreatePowerUpElements(IElement powerUp, MagicEffectDefinition definition)
        => definition.PowerUpDefinitions
            .Select(def => new ElementWithTarget(
                powerUp,
                def.TargetAttribute ?? throw new InvalidOperationException(
                    $"MagicEffectDefinition {definition.GetId()} has no target attribute.")))
            .ToArray();

    private bool ArmTimer(TimeSpan duration, bool start)
    {
        lock (this._timerGate)
        {
            if (this._expiring || this.IsDisposed || this.IsDisposing)
            {
                return false;
            }

            var wasStarted = this._started;
            this.Duration = duration;
            this._lastReset = this._clock.GetTimestamp();
            this._started |= start;
            if (this._started)
            {
                this._finishTimer.Change(TimerDueTime(duration), Timeout.InfiniteTimeSpan);
                if (!wasStarted && this._periodicTimer is not null)
                {
                    this._periodicTimer.Change(this._periodicTickInterval, this._periodicTickInterval);
                }
            }

            return true;
        }
    }

    private bool TryClaimTimersForDisposal(out ITimer? periodicTimer, out ITimer? finishTimer)
    {
        lock (this._timerGate)
        {
            this._expiring = true;
            if (this._timersDisposed)
            {
                periodicTimer = null;
                finishTimer = null;
                return false;
            }

            this._timersDisposed = true;
            periodicTimer = this._periodicTimer;
            finishTimer = this._finishTimer;
            periodicTimer?.Change(Timeout.InfiniteTimeSpan, Timeout.InfiniteTimeSpan);
            return true;
        }
    }

    private static TimeSpan TimerDueTime(TimeSpan duration)
        => duration == Timeout.InfiniteTimeSpan ? duration
            : TimeSpan.FromMilliseconds(Math.Clamp(duration.TotalMilliseconds, 0, uint.MaxValue - 1d));

    [System.Diagnostics.CodeAnalysis.SuppressMessage("Usage", "VSTHRD100:Avoid async void methods",
        Justification = "Catching all Exceptions.")]
    private async void OnPeriodicTimerTick(object? state)
    {
        if (!this.CanRunPeriodicTick())
        {
            return;
        }

        if (Interlocked.CompareExchange(ref this._isPeriodicTickRunning, 1, 0) != 0)
        {
            return;
        }

        try
        {
            if (!this.CanRunPeriodicTick())
            {
                return;
            }

            await this.OnPeriodicTickAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.OnPeriodicTickError(ex);
        }
        finally
        {
            Interlocked.Exchange(ref this._isPeriodicTickRunning, 0);
        }
    }

    [System.Diagnostics.CodeAnalysis.SuppressMessage("Usage", "VSTHRD100:Avoid async void methods",
        Justification = "Catching all Exceptions.")]
    private async void OnTimerTimeout(object? state)
    {
        try
        {
            lock (this._timerGate)
            {
                if (this._expiring || this.IsDisposed || this.IsDisposing || !this._started)
                {
                    return;
                }

                var remaining = this.Duration - this._clock.GetElapsedTime(this._lastReset);
                if (this.Duration == Timeout.InfiniteTimeSpan || remaining > TimeSpan.Zero)
                {
                    var dueTime = this.Duration == Timeout.InfiniteTimeSpan ? this.Duration : remaining;
                    this._finishTimer.Change(TimerDueTime(dueTime), Timeout.InfiniteTimeSpan);
                    return;
                }

                this._expiring = true;
                this._periodicTimer?.Change(Timeout.InfiniteTimeSpan, Timeout.InfiniteTimeSpan);
            }

            await this.DisposeAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            if (this.Logger is { } logger)
            {
                logger.LogError(ex, "Unhandled error during timeout of magic effect {EffectId}", this.Id);
            }
            else
            {
                Trace.TraceError("Unhandled error during timeout of magic effect {0}: {1}", this.Id, ex);
            }
        }
    }

    private async ValueTask OnEffectTimeOutAsync()
    {
        try
        {
            if (this.EffectTimeOut is { } eventHandler)
            {
                await eventHandler(this).ConfigureAwait(false);
            }

            if (!this.IsDisposed && !this.IsDisposing)
            {
                await this.DisposeAsync().ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            if (this.Logger is { } logger)
            {
                logger.LogError(ex, "Unhandled error during timeout cleanup of magic effect {EffectId}", this.Id);
            }
            else
            {
                Trace.TraceError("Unhandled error during timeout cleanup of magic effect {0}: {1}", this.Id, ex);
            }
        }
    }

    /// <summary>
    /// Holds the element containing the boost value with its target attribute.
    /// </summary>
    public class ElementWithTarget
    {
        /// <summary>
        /// Initializes a new instance of the <see cref="ElementWithTarget"/> class.
        /// </summary>
        /// <param name="element">The element.</param>
        /// <param name="target">The target attribute.</param>
        public ElementWithTarget(IElement element, AttributeDefinition target)
        {
            this.Element = element;
            this.Target = target;
        }

        /// <summary>
        /// Gets the element containing the boost value.
        /// </summary>
        public IElement Element { get; }

        /// <summary>
        /// Gets the target attribute.
        /// </summary>
        public AttributeDefinition Target { get; }
    }
}