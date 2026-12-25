// <copyright file="Walker.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 模块导读
// 职责：管理单个 ISupportWalk 实体的路径队列、步进偏移补偿与取消生命周期。
// 入口：InitializeWalkToAsync / StartWalkAsync / StopAsync / GetDirectionsAsync / GetStepsAsync / Dispose。
// 协作者：WalkScheduler 负责定时触发；ISupportWalk 与 IRotatable 在 _walkLock 屏障内更新位置与朝向。
// 不变量：锁序严格为 _walkLock -> WalkScheduler 分片锁；StepDelay 在锁外计算，StopAsync/Dispose 后不再覆写坐标。
namespace MUnique.OpenMU.GameLogic;

using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Class which manages walking for instances of <see cref="ISupportWalk"/>.
/// </summary>
public sealed class Walker : IDisposable
{
    private readonly ISupportWalk _walkSupporter;
    private readonly Queue<WalkingStep> _nextSteps = new(5);

    /// <summary>
    /// This array keeps all steps of the current walk.
    /// </summary>
    private readonly WalkingStep[] _currentWalkSteps = new WalkingStep[16];

    private readonly Lock _walkLock = new();
    private readonly WalkScheduler _scheduler;
    private readonly WalkScheduler.Entry _scheduleEntry;

    /// <summary>
    /// The number of steps which are stored in <see cref="_currentWalkSteps"/> for the current walk.
    /// </summary>
    private int _currentWalkStepCount;
    private bool _isDisposed;
    private Guid _currentWalkToken;
    private long _walkGeneration;
    private long _previousStepStartTimestamp;
    private TimeSpan _previousStepDelay;
    private bool _hasPendingStepDelay;

    /// <summary>
    /// Initializes a new instance of the <see cref="Walker" /> class.
    /// </summary>
    /// <param name="walkSupporter">The walk supporter.</param>
    /// <param name="stepDelay">The delay between performing a step.</param>
    public Walker(ISupportWalk walkSupporter, Func<WalkingStep?, TimeSpan> stepDelay)
        : this(walkSupporter, stepDelay, WalkScheduler.Shared)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="Walker" /> class with an explicit scheduler.
    /// </summary>
    /// <param name="walkSupporter">The walk supporter.</param>
    /// <param name="stepDelay">The delay between performing a step.</param>
    /// <param name="scheduler">The scheduler that drives walk step callbacks.</param>
    internal Walker(ISupportWalk walkSupporter, Func<WalkingStep?, TimeSpan> stepDelay, WalkScheduler scheduler)
    {
        this._walkSupporter = walkSupporter;
        this.StepDelay = stepDelay;
        this._scheduler = scheduler;
        this._scheduleEntry = scheduler.CreateEntry(this.ExecuteScheduledStep);
    }

    /// <summary>
    /// Gets the current walk target.
    /// </summary>
    public Point CurrentTarget { get; private set; }

    private Func<WalkingStep?, TimeSpan> StepDelay { get; }

    /// <summary>
    /// Initializes a new walk to the specified target with the specified steps.
    /// </summary>
    /// <param name="target">The target coordinates.</param>
    /// <param name="steps">The steps.</param>
    /// <returns>A walk token, if it was initialized.</returns>
    public ValueTask<Guid> InitializeWalkToAsync(Point target, Memory<WalkingStep> steps)
    {
        if (Volatile.Read(ref this._isDisposed))
        {
            return ValueTask.FromResult(Guid.Empty);
        }

        if (steps.Length > 16)
        {
            throw new ArgumentException("Maximum number of steps (16) exceeded.", nameof(steps));
        }

        lock (this._walkLock)
        {
            if (this._isDisposed)
            {
                return ValueTask.FromResult(Guid.Empty);
            }

            // End the running walk before the new steps go into the queue: otherwise a callback of the
            // previous walk could dequeue and execute the new walk's steps before StartWalkAsync runs.
            this.StopCurrentWalk();

            this.CurrentTarget = target;
            this.EnqueueSteps(steps.Span);

            var walkToken = Guid.CreateVersion7();
            this._currentWalkToken = walkToken;
            return ValueTask.FromResult(walkToken);
        }
    }

    /// <summary>
    /// Starts the previously initialized walk.
    /// </summary>
    /// <param name="walkToken">The walk token.</param>
    /// <returns>A completed <see cref="ValueTask"/>.</returns>
    public ValueTask StartWalkAsync(Guid walkToken)
    {
        lock (this._walkLock)
        {
            if (this._isDisposed || walkToken == Guid.Empty || walkToken != this._currentWalkToken)
            {
                return ValueTask.CompletedTask;
            }

            // Advancing the generation invalidates any in-flight callback from an earlier start of this
            // or a previous walk, and re-arming the reusable entry replaces any queued deadline in place.
            var generation = ++this._walkGeneration;
            this._hasPendingStepDelay = false;
            this._previousStepStartTimestamp = 0;
            this._previousStepDelay = TimeSpan.Zero;
            this._scheduler.Schedule(this._scheduleEntry, Stopwatch.GetTimestamp(), generation);
        }

        return ValueTask.CompletedTask;
    }

    /// <summary>
    /// Gets the directions of the steps which are about to happen next by writing them into the given span.
    /// </summary>
    /// <param name="directions">The directions.</param>
    /// <returns>The number of written directions.</returns>
    public ValueTask<int> GetDirectionsAsync(Memory<Direction> directions)
    {
        lock (this._walkLock)
        {
            var stepCount = Math.Min(this._currentWalkStepCount, directions.Length);
            var target = directions.Span;
            var source = this._currentWalkSteps.AsSpan(0, stepCount);
            for (var i = 0; i < stepCount; i++)
            {
                target[i] = source[i].Direction;
            }

            return ValueTask.FromResult(stepCount);
        }
    }

    /// <summary>
    /// Gets the steps which are about to happen next by writing them into the given span.
    /// </summary>
    /// <param name="steps">The steps.</param>
    /// <returns>The number of written steps.</returns>
    public ValueTask<int> GetStepsAsync(Memory<WalkingStep> steps)
    {
        lock (this._walkLock)
        {
            var stepCount = Math.Min(this._currentWalkStepCount, steps.Length);
            this._currentWalkSteps.AsSpan(0, stepCount).CopyTo(steps.Span);
            return ValueTask.FromResult(stepCount);
        }
    }

    /// <summary>
    /// Stops the walk which is currently running - whichever one that is.
    /// </summary>
    /// <returns>A completed <see cref="ValueTask"/>.</returns>
    public ValueTask StopAsync()
    {
        lock (this._walkLock)
        {
            this.StopCurrentWalk();
        }

        return ValueTask.CompletedTask;
    }

    /// <summary>
    /// Performs application-defined tasks associated with freeing, releasing, or resetting unmanaged resources.
    /// </summary>
    public void Dispose()
    {
        lock (this._walkLock)
        {
            if (this._isDisposed)
            {
                return;
            }

            this._isDisposed = true;
            this.StopCurrentWalk();
        }
    }

    /// <summary>
    /// Aborts a pending or running walk if its token matches <paramref name="token"/>.
    /// </summary>
    /// <param name="token">The walk token to abort.</param>
    /// <returns>A completed <see cref="ValueTask"/>.</returns>
    internal ValueTask AbortPendingAsync(Guid token)
    {
        lock (this._walkLock)
        {
            if (token == this._currentWalkToken)
            {
                this.StopCurrentWalk();
            }
        }

        return ValueTask.CompletedTask;
    }

    private void EnqueueSteps(ReadOnlySpan<WalkingStep> steps)
    {
        this._currentWalkStepCount = steps.Length;
        this._nextSteps.Clear();
        var index = steps.Length - 1;
        foreach (var step in steps)
        {
            this._nextSteps.Enqueue(step);
            this._currentWalkSteps[index] = step;
            index--;
        }
    }

    /// <summary>
    /// Ends the currently running walk and resets the walk state. The caller must hold <see cref="_walkLock"/>.
    /// </summary>
    private void StopCurrentWalk()
    {
        this._walkGeneration++;
        this._scheduler.Unschedule(this._scheduleEntry);
        this._nextSteps.Clear();
        this._currentWalkStepCount = 0;
        this._currentWalkToken = Guid.Empty;
        this.CurrentTarget = default;
        this._hasPendingStepDelay = false;
        this._previousStepStartTimestamp = 0;
        this._previousStepDelay = TimeSpan.Zero;
    }

    private void ExecuteScheduledStep(long generation)
    {
        var lastOffset = TimeSpan.Zero;
        var isFirstIteration = true;

        try
        {
            while (true)
            {
                var stepStartTimestamp = Stopwatch.GetTimestamp();
                if (!this.TryApplyNextStepLocked(generation, isFirstIteration, ref lastOffset, out var step))
                {
                    return;
                }

                isFirstIteration = false;

                var delay = this.StepDelay(step);
                var nextDelay = delay - lastOffset;
                if (nextDelay <= TimeSpan.Zero)
                {
                    lastOffset = nextDelay.Negate();
                    continue;
                }

                this.ScheduleNextStepIfCurrent(generation, stepStartTimestamp, delay, nextDelay);
                return;
            }
        }
        catch (Exception ex)
        {
            Trace.TraceError("Walk step failed: {0}", ex);
            this.StopOwnWalk(generation);
        }
    }

    private bool TryApplyNextStepLocked(
        long generation,
        bool isFirstIteration,
        ref TimeSpan lastOffset,
        out WalkingStep nextStep)
    {
        lock (this._walkLock)
        {
            if (this._isDisposed || generation != this._walkGeneration)
            {
                nextStep = default;
                return false;
            }

            if (isFirstIteration && this._hasPendingStepDelay)
            {
                lastOffset = Stopwatch.GetElapsedTime(this._previousStepStartTimestamp) - this._previousStepDelay;
                this._hasPendingStepDelay = false;
            }

            if (this.ShouldWalkerStop())
            {
                this.StopCurrentWalk();
                nextStep = default;
                return false;
            }

            nextStep = this._nextSteps.Dequeue();

            // Apply Position/Rotation under _walkLock so StopAsync/Dispose form a strict happens-before
            // barrier against stale steps; System.Threading.Lock is re-entrant for same-thread callbacks.
            this._walkSupporter.Position = nextStep.To;
            if (this._isDisposed || generation != this._walkGeneration)
            {
                return false;
            }

            if (this._walkSupporter is IRotatable rotatable)
            {
                rotatable.Rotation = nextStep.Direction;
            }

            return true;
        }
    }

    private void ScheduleNextStepIfCurrent(
        long generation,
        long stepStartTimestamp,
        TimeSpan delay,
        TimeSpan nextDelay)
    {
        var dueTimestamp = WalkScheduler.ComputeDueTimestamp(Stopwatch.GetTimestamp(), nextDelay);
        lock (this._walkLock)
        {
            if (this._isDisposed || generation != this._walkGeneration)
            {
                return;
            }

            this._previousStepStartTimestamp = stepStartTimestamp;
            this._previousStepDelay = delay;
            this._hasPendingStepDelay = true;
            this._scheduler.Schedule(this._scheduleEntry, dueTimestamp, generation);
        }
    }

    private void StopOwnWalk(long generation)
    {
        lock (this._walkLock)
        {
            if (generation == this._walkGeneration)
            {
                this.StopCurrentWalk();
            }
        }
    }

    private bool ShouldWalkerStop() =>
        !((this._walkSupporter as IAttackable)?.IsActive() ?? false) || this._nextSteps.Count <= 0;
}
