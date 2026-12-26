// <copyright file="AiScheduleBinding.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

using System.Threading;

/// <summary>A cancelable observation/life epoch. Old continuations never take over a newer epoch.</summary>
internal sealed class AiScheduleBinding(Func<CancellationToken, ValueTask> tick)
{
    private static readonly AsyncLocal<ExecutionScope?> ExecutingBinding = new();

    private readonly object _gate = new();
    private MapAiScheduler.Registration? _current;
    private GameMap? _boundMap;
    private Task _draining = Task.CompletedTask;
    private int _executing;
    private bool _disposed;

    internal void Start(NonPlayerCharacter npc)
    {
        MapAiScheduler.Registration? stale = null;
        TaskCompletionSource? stopping = null;
        lock (this._gate)
        {
            if (this._disposed || npc.IsDisposing || npc.IsDisposed)
            {
                return;
            }

            if (this._current is not null)
            {
                if (ReferenceEquals(this._boundMap, npc.CurrentMap))
                {
                    return;
                }

                stale = this._current;
                this._current = null;
                this._boundMap = null;
                stopping = this.TrackPendingStopLocked();
            }

            this._boundMap = npc.CurrentMap;
            this._current = npc.CurrentMap.AiScheduler.Schedule(npc.Id, npc.Definition.AttackDelay, this.RunAsync);
        }

        if (stale is not null)
        {
            CompleteStop(stale, stopping!);
        }
    }

    internal void Stop(bool permanently = false)
    {
        _ = this.StopAsync(permanently);
    }

    internal Task StopAsync(bool permanently = false)
    {
        MapAiScheduler.Registration? old;
        TaskCompletionSource? stopping = null;
        Task drain;
        lock (this._gate)
        {
            this._disposed |= permanently;
            old = this._current;
            this._current = null;
            this._boundMap = null;
            if (old is not null)
            {
                stopping = this.TrackPendingStopLocked();
            }

            if (this._draining.IsCompleted)
            {
                this._draining = Task.CompletedTask;
            }

            drain = this._draining;
        }

        if (old is not null)
        {
            CompleteStop(old, stopping!);
        }

        // A tick callback can trigger a map transfer or pause on its own binding; cancel without self-deadlock.
        return ExecutingBinding.Value is { IsActive: true } scope && ReferenceEquals(scope.Binding, this)
            ? Task.CompletedTask
            : drain;
    }

    private TaskCompletionSource TrackPendingStopLocked()
    {
        var stopping = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        this._draining = this._draining.IsCompleted
            ? stopping.Task
            : Task.WhenAll(this._draining, stopping.Task);
        return stopping;
    }

    private static void CompleteStop(MapAiScheduler.Registration registration, TaskCompletionSource stopping)
    {
        Task stopTask;
        try
        {
            stopTask = registration.Stop();
        }
        catch
        {
            stopping.TrySetResult();
            throw;
        }

        if (stopTask.IsCompleted)
        {
            _ = stopTask.Exception;
            stopping.TrySetResult();
            return;
        }

        _ = stopTask.ContinueWith(
            static (task, state) =>
            {
                _ = task.Exception;
                ((TaskCompletionSource)state!).TrySetResult();
            },
            stopping,
            CancellationToken.None,
            TaskContinuationOptions.ExecuteSynchronously,
            TaskScheduler.Default);
    }

    private async ValueTask RunAsync(CancellationToken token)
    {
        if (Interlocked.Exchange(ref this._executing, 1) != 0)
        {
            return;
        }

        var scope = new ExecutionScope(this);
        var previous = ExecutingBinding.Value;
        ExecutingBinding.Value = scope;
        try
        {
            if (!token.IsCancellationRequested)
            {
                await tick(token).ConfigureAwait(false);
            }
        }
        finally
        {
            scope.Complete();
            ExecutingBinding.Value = previous;
            Volatile.Write(ref this._executing, 0);
        }
    }

    private sealed class ExecutionScope(AiScheduleBinding binding)
    {
        private volatile bool _active = true;

        internal AiScheduleBinding Binding { get; } = binding;

        internal bool IsActive => this._active;

        internal void Complete() => this._active = false;
    }
}
