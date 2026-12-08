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
    private readonly List<Task> _receipts = [];

    internal enum Kind
    {
        Added,
        Removed,
        Entered,
        Left,
    }

    internal void Post(IBucketMapObserver observer, Kind kind, ILocateable? item = null, ILocateable[]? group = null)
    {
        var box = Mailboxes.GetValue(observer, static o => new(o));
        var done = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        lock (box.Queue)
        {
            box.Queue.Enqueue(new(kind, item, group, done));
            if (!box.Running)
            {
                box.Running = true;
                this._starters.Add(box);
            }
        }

        this._receipts.Add(done.Task);
    }

    internal void PostWakeup(IBucketMapObserver observer, Task receipt, bool enqueueWakeup)
    {
        if (enqueueWakeup)
        {
            var box = Mailboxes.GetValue(observer, static o => new(o));
            lock (box.Queue)
            {
                box.Queue.Enqueue(new(Kind.Entered, null, [], null));
                if (!box.Running)
                {
                    box.Running = true;
                    this._starters.Add(box);
                }
            }
        }

        this._receipts.Add(receipt);
    }

    internal async ValueTask FlushAsync()
    {
        for (var i = 0; i < this._starters.Count; i++)
        {
            _ = this._starters[i].RunAsync();
        }

        if (CurrentCallback.Value is { Active: true })
        {
            // A view can synchronously await a map operation. Its topology is already committed;
            // waiting on itself (or on a second view waiting for it) would deadlock the FIFO.
            return;
        }

        if (this._receipts.Count == 1)
        {
            await this._receipts[0].ConfigureAwait(false);
            return;
        }

        if (this._receipts.Count > 1)
        {
            await Task.WhenAll(this._receipts).ConfigureAwait(false);
        }
    }

    private readonly record struct Notice(
        Kind Kind,
        ILocateable? Item,
        ILocateable[]? Group,
        TaskCompletionSource? Done);

    private sealed class Scope
    {
        internal volatile bool Active = true;
    }

    private sealed class Mailbox(IBucketMapObserver observer)
    {
        internal Queue<Notice> Queue { get; } = new();

        internal bool Running { get; set; }

        internal async Task RunAsync()
        {
            var parent = CurrentCallback.Value;
            var scope = new Scope();
            CurrentCallback.Value = scope;
            try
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

                    try
                    {
                        await (notice.Kind switch
                        {
                            Kind.Added => observer.LocateableAddedAsync(notice.Item!),
                            Kind.Removed => observer.LocateableRemovedAsync(notice.Item!),
                            Kind.Entered => observer.NewLocateablesInScopeAsync(notice.Group!),
                            _ => observer.LocateablesOutOfScopeAsync(notice.Group!),
                        }).ConfigureAwait(false);
                        notice.Done?.TrySetResult();
                    }
                    catch (Exception ex)
                    {
                        Trace.TraceError("AOI notification failed: {0}", ex);
                        if (notice.Done is { } done)
                        {
                            done.TrySetException(ex);
                            _ = done.Task.Exception;
                        }
                    }
                }
            }
            finally
            {
                scope.Active = false;
                CurrentCallback.Value = parent;
            }
        }
    }
}
