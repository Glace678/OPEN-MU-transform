// <copyright file="PlugInDispatchSnapshotTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.PlugIns.Tests;

using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Nito.AsyncEx;

/// <summary>
/// Verifies the real Roslyn-generated dispatch proxy, including its warm allocation contract.
/// </summary>
[TestFixture]
public sealed class PlugInDispatchSnapshotTests
{
    private const int Iterations = 100_000;

    /// <summary>
    /// A synthetic plugin point with synchronous and asynchronous entry points.
    /// </summary>
    [PlugInPoint("Dispatch snapshot test", "Synthetic dispatch")]
    public interface IDispatchPoint
    {
        /// <summary>Dispatches synchronously.</summary>
        /// <param name="args">Cancellation state.</param>
        void Invoke(CancelEventArgs args);

        /// <summary>Dispatches a value task.</summary>
        /// <param name="args">Cancellation state.</param>
        /// <returns>Dispatch completion.</returns>
        ValueTask InvokeAsync(CancelEventArgs args);

        /// <summary>Dispatches a task.</summary>
        /// <param name="args">Cancellation state.</param>
        /// <returns>Dispatch completion.</returns>
        Task InvokeTaskAsync(CancelEventArgs args);
    }

    /// <summary>Measures warm allocation and throughput against the previous snapshot algorithm.</summary>
    [Test]
    public void WarmDispatchDoesNotAllocate()
    {
        var manager = CreateManager();
        var handler = new FastHandler();
        var args = new CancelEventArgs();
        manager.RegisterPlugInAtPlugInPoint<IDispatchPoint>(handler);
        var proxy = manager.GetPlugInPoint<IDispatchPoint>()!;
        var legacy = new LegacySnapshotDispatch(handler);
        Action invoke = () => proxy.Invoke(args);
        Action invokeValueTask = () => proxy.InvokeAsync(args).GetAwaiter().GetResult();

        var syncBytes = MeasureAllocation(invoke);
        var valueTaskBytes = MeasureAllocation(invokeValueTask);
        manager.DeactivatePlugIn<FastHandler>();
        var emptyBytes = MeasureAllocation(invokeValueTask);
        manager.ActivatePlugIn<FastHandler>();

        Action invokeLegacy = () => legacy.Invoke(args);
        var legacyBytes = MeasureAllocation(invokeLegacy);
        var (currentTicks, legacyTicks) = BestPairedTimes(invoke, invokeLegacy);
        double speedup = legacyTicks / (double)currentTicks;
        TestContext.WriteLine($"Allocated bytes / {Iterations}: void {syncBytes}, "
            + $"completed ValueTask {valueTaskBytes}, empty ValueTask {emptyBytes}, legacy {legacyBytes}.");
        TestContext.WriteLine($"Best paired of 7 batches per implementation: proxy {currentTicks} ticks, "
            + $"legacy {legacyTicks} ticks, speedup {speedup:F2}x.");
        Assert.Multiple(() =>
        {
            Assert.That(syncBytes, Is.Zero);
            Assert.That(valueTaskBytes, Is.Zero);
            Assert.That(emptyBytes, Is.Zero);
            Assert.That(legacyBytes, Is.GreaterThan(0));
            Assert.That(speedup, Is.GreaterThanOrEqualTo(1.5));
        });
    }

    /// <summary>In-flight invocations retain their initial snapshot after cancellation or activation writes.</summary>
    [TestCase(true)]
    [TestCase(false)]
    public async Task InFlightSnapshotSurvivesActivationAsync(bool cancel)
    {
        var manager = CreateManager();
        var blocking = new PendingHandler(cancel);
        var follower = new FastHandler();
        manager.RegisterPlugInAtPlugInPoint<IDispatchPoint>(blocking);
        manager.RegisterPlugInAtPlugInPoint<IDispatchPoint>(follower);
        var proxy = manager.GetPlugInPoint<IDispatchPoint>()!;
        var pending = proxy.InvokeAsync(new CancelEventArgs());
        Assert.That(pending.IsCompleted, Is.False);

        manager.DeactivatePlugIn<FastHandler>();
        blocking.Release.TrySetResult();
        await pending.AsTask().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(follower.ValueTaskCalls, Is.EqualTo(cancel ? 0 : 1));

        await proxy.InvokeAsync(new CancelEventArgs()).ConfigureAwait(false);
        Assert.That(follower.ValueTaskCalls, Is.EqualTo(cancel ? 0 : 1));

        manager.ActivatePlugIn<FastHandler>();
        await proxy.InvokeTaskAsync(new CancelEventArgs()).ConfigureAwait(false);
        Assert.That(follower.TaskCalls, Is.EqualTo(cancel ? 0 : 1));
    }

    /// <summary>Eight writers and eight readers can operate on the same plugin point.</summary>
    [Test]
    public async Task ConcurrentReadersAndWritersKeepStableSnapshotsAsync()
    {
        var manager = CreateManager();
        manager.RegisterPlugInAtPlugInPoint<IDispatchPoint>(new FastHandler());
        var proxy = manager.GetPlugInPoint<IDispatchPoint>()!;
        var jobs = Enumerable.Range(0, 16).Select(rank => Task.Run(() =>
        {
            for (var i = 0; i < 2_000; i++)
            {
                if (rank < 8)
                {
                    manager.ActivatePlugIn<FastHandler>();
                    manager.DeactivatePlugIn<FastHandler>();
                }
                else
                {
                    proxy.Invoke(new CancelEventArgs());
                    proxy.InvokeAsync(new CancelEventArgs()).GetAwaiter().GetResult();
                }
            }
        })).ToArray();

        await Task.WhenAll(jobs).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(manager.GetActivePlugInsOf<IDispatchPoint>(), Is.Empty);
        manager.ActivatePlugIn<FastHandler>();
        Assert.That(manager.GetActivePlugInsOf<IDispatchPoint>().Count(), Is.EqualTo(1));
    }

    private static PlugInManager CreateManager()
        => new(null, NullLoggerFactory.Instance, null, null);

    private static long MeasureAllocation(Action action)
    {
        for (var i = 0; i < 20_000; i++)
        {
            action();
        }

        var before = GC.GetAllocatedBytesForCurrentThread();
        for (var i = 0; i < Iterations; i++)
        {
            action();
        }

        return GC.GetAllocatedBytesForCurrentThread() - before;
    }

    private static (long Current, long Legacy) BestPairedTimes(Action current, Action legacy)
    {
        var bestCurrent = long.MaxValue;
        var bestLegacy = long.MaxValue;
        for (var sample = 0; sample < 7; sample++)
        {
            var currentFirst = (sample & 1) == 0;
            if (currentFirst)
            {
                bestCurrent = Math.Min(bestCurrent, TimeBatch(current));
                bestLegacy = Math.Min(bestLegacy, TimeBatch(legacy));
            }
            else
            {
                bestLegacy = Math.Min(bestLegacy, TimeBatch(legacy));
                bestCurrent = Math.Min(bestCurrent, TimeBatch(current));
            }
        }

        return (bestCurrent, bestLegacy);
    }

    private static long TimeBatch(Action action)
    {
        var start = Stopwatch.GetTimestamp();
        for (var i = 0; i < Iterations; i++)
        {
            action();
        }

        return Stopwatch.GetTimestamp() - start;
    }

    [Guid("3B579DE9-E26C-423B-B6D9-95483756955B")]
    private sealed class FastHandler : IDispatchPoint
    {
        private int _syncCalls;
        private int _valueTaskCalls;
        private int _taskCalls;

        public int ValueTaskCalls => this._valueTaskCalls;

        public int TaskCalls => this._taskCalls;

        public void Invoke(CancelEventArgs args) => Interlocked.Increment(ref this._syncCalls);

        public ValueTask InvokeAsync(CancelEventArgs args)
        {
            Interlocked.Increment(ref this._valueTaskCalls);
            return ValueTask.CompletedTask;
        }

        public Task InvokeTaskAsync(CancelEventArgs args)
        {
            Interlocked.Increment(ref this._taskCalls);
            return Task.CompletedTask;
        }
    }

    [Guid("592D67B4-EA9B-4930-9524-3CF40CB5793B")]
    private sealed class PendingHandler(bool cancel) : IDispatchPoint
    {
        public TaskCompletionSource Release { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public void Invoke(CancelEventArgs args) => args.Cancel = cancel;

        public async ValueTask InvokeAsync(CancelEventArgs args)
        {
            await this.Release.Task.ConfigureAwait(false);
            args.Cancel = cancel;
        }

        public Task InvokeTaskAsync(CancelEventArgs args) => this.InvokeAsync(args).AsTask();
    }

    private sealed class LegacySnapshotDispatch(IDispatchPoint handler)
    {
        private readonly AsyncReaderWriterLock _guard = new();
        private readonly List<IDispatchPoint> _active = [handler];

        public void Invoke(CancelEventArgs args)
        {
            List<IDispatchPoint> snapshot;
            using (this._guard.ReaderLock())
            {
                snapshot = new(this._active);
            }

            foreach (var plugin in snapshot)
            {
                if (!args.Cancel)
                {
                    plugin.Invoke(args);
                }
            }
        }
    }
}
