// <copyright file="AoiDelivery.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Diagnostics;
using System.Runtime.CompilerServices;
using System.Threading;

/// <summary>
/// Commit visibility changes before calling user code. Each recipient consumes its own FIFO,
/// shared across maps, so an old leave cannot overtake a new enter. Unrelated recipients progress independently.
/// </summary>
internal sealed class AoiDelivery
{
    private static readonly ConditionalWeakTable<IBucketMapObserver, Mailbox> Mailboxes = new();
    private static readonly AsyncLocal<Scope?> CurrentCallback = new();
    private readonly List<Mailbox> _starters = [];
    private readonly Completion _completion;
    private readonly bool _root;
    private int _flushed;

    /// <summary>Initializes a new instance of the <see cref="AoiDelivery"/> class with a transitive receipt.</summary>
    internal AoiDelivery()
    {
        var scope = CurrentCallback.Value;
        if (scope is { Active: true } && scope.Group.TryReserve())
        {
            this._completion = scope.Group;
        }
        else
        {
            this._root = true;
            this._completion = new Completion();
        }
    }

    /// <summary>The adapter callback associated with a committed visibility change.</summary>
    internal enum Kind
    {
        /// <summary>One moving entity entered a watched bucket.</summary>
        Added,

        /// <summary>One moving entity left a watched bucket.</summary>
        Removed,

        /// <summary>The observer entered a new set of buckets.</summary>
        Entered,

        /// <summary>The observer left a set of buckets.</summary>
        Left,
    }

    /// <summary>Queues a committed change while the map still orders its mutations.</summary>
    /// <param name="observer">The observer receiving the change.</param>
    /// <param name="kind">The appropriate callback.</param>
    /// <param name="item">A single changed entity, if applicable.</param>
    /// <param name="group">An immutable group of changed entities, if applicable.</param>
    internal void Post(IBucketMapObserver observer, Kind kind, ILocateable? item = null, ILocateable[]? group = null)
    {
        var box = Mailboxes.GetValue(observer, static o => new(o));
        this._completion.Add();
        lock (box.Queue)
        {
            box.Queue.Enqueue(new(kind, item, group, this._completion));
            if (!box.Running)
            {
                box.Running = true;
                this._starters.Add(box);
            }
        }
    }

    /// <summary>Starts pending mailboxes; external callers wait for all causally nested notifications.</summary>
    /// <returns>The transitive receipt, or an immediate return to a reentrant callback.</returns>
    internal ValueTask FlushAsync()
    {
        this.Start();

        // The inner callback cannot await its own FIFO; its root owns the transitive receipt.
        return this._root ? new ValueTask(this._completion.Task) : ValueTask.CompletedTask;
    }

    /// <summary>Starts pending recipients exactly once, outside the topology lock.</summary>
    internal void Start()
    {
        if (Interlocked.Exchange(ref this._flushed, 1) == 0)
        {
            foreach (var starter in this._starters)
            {
                _ = starter.RunAsync();
            }

            this._completion.Finish(null);
        }
    }

    private readonly record struct Notice(Kind Kind, ILocateable? Item, ILocateable[]? Group, Completion Receipt);

    private sealed class Completion
    {
        private readonly TaskCompletionSource _done = new(TaskCreationOptions.RunContinuationsAsynchronously);
        private Exception? _firstError;
        private int _pending = 1;

        internal Task Task => this._done.Task;

        internal void Add() => Interlocked.Increment(ref this._pending);

        internal bool TryReserve()
        {
            int pending = Volatile.Read(ref this._pending);
            while (pending > 0)
            {
                int prior = Interlocked.CompareExchange(ref this._pending, checked(pending + 1), pending);
                if (prior == pending)
                {
                    return true;
                }

                pending = prior;
            }

            return false;
        }

        internal void Finish(Exception? error)
        {
            if (error is not null)
            {
                Interlocked.CompareExchange(ref this._firstError, error, null);
            }

            if (Interlocked.Decrement(ref this._pending) != 0)
            {
                return;
            }

            if (Volatile.Read(ref this._firstError) is { } failure)
            {
                this._done.TrySetException(failure);
                _ = this._done.Task.Exception;
            }
            else
            {
                this._done.TrySetResult();
            }
        }
    }

    private sealed class Scope(Completion group)
    {
        private int _active = 1;

        internal Completion Group { get; } = group;

        internal bool Active => Volatile.Read(ref this._active) != 0;

        internal void Close() => Volatile.Write(ref this._active, 0);
    }

    private sealed class Mailbox(IBucketMapObserver observer)
    {
        internal Queue<Notice> Queue { get; } = new();

        internal bool Running { get; set; }

        internal async Task RunAsync()
        {
            while (true)
            {
                Notice notice;
                lock (this.Queue)
                {
                    if (!this.Queue.TryDequeue(out notice))
                    {
                        this.Running = false;
                        return;
                    }
                }

                var parent = CurrentCallback.Value;
                var scope = new Scope(notice.Receipt);
                CurrentCallback.Value = scope;
                Exception? error = null;
                try
                {
                    await (notice.Kind switch
                    {
                        Kind.Added => observer.LocateableAddedAsync(notice.Item!),
                        Kind.Removed => observer.LocateableRemovedAsync(notice.Item!),
                        Kind.Entered => observer.NewLocateablesInScopeAsync(notice.Group!),
                        _ => observer.LocateablesOutOfScopeAsync(notice.Group!),
                    }).ConfigureAwait(false);
                }
                catch (Exception ex)
                {
                    Trace.TraceError("AOI notification failed: {0}", ex);
                    error = ex;
                }
                finally
                {
                    scope.Close();
                    CurrentCallback.Value = parent;
                    notice.Receipt.Finish(error);
                }
            }
        }
    }
}
