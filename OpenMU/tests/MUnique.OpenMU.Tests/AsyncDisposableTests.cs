// <copyright file="AsyncDisposableTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using MUnique.OpenMU.GameLogic;

/// <summary>
/// Deterministic concurrency and fault-handling tests for <see cref="AsyncDisposable"/> and <see cref="Disposable"/>.
/// </summary>
[TestFixture]
public class AsyncDisposableTests
{
    /// <summary>
    /// Verifies that a concurrent <see cref="AsyncDisposable.DisposeAsync"/> caller awaits the same in-flight
    /// disposal task until <see cref="AsyncDisposable.DisposeAsyncCore"/> finishes.
    /// </summary>
    [Test]
    public async Task ConcurrentDisposeAsyncWaitsForInFlightDisposeAsyncCoreAsync()
    {
        var enteredCore = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseCore = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var subject = new GatedAsyncDisposable(enteredCore, releaseCore);

        var firstDisposeTask = subject.DisposeAsync().AsTask();
        await enteredCore.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(subject.IsDisposing, Is.True);
        Assert.That(subject.IsDisposed, Is.False);

        var secondDisposeTask = subject.DisposeAsync().AsTask();

        Assert.That(firstDisposeTask.IsCompleted, Is.False);
        Assert.That(secondDisposeTask.IsCompleted, Is.False);
        Assert.That(subject.DisposeAsyncCoreEnterCount, Is.EqualTo(1));

        releaseCore.SetResult();

        await Task.WhenAll(firstDisposeTask, secondDisposeTask).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(subject.IsDisposed, Is.True);
        Assert.That(subject.IsDisposing, Is.False);
        Assert.That(subject.DisposeAsyncCoreEnterCount, Is.EqualTo(1));
        Assert.That(subject.DisposeManagedCount, Is.EqualTo(1));
    }

    /// <summary>
    /// Verifies that when <see cref="AsyncDisposable.DisposeAsyncCore"/> throws, concurrent callers observe the fault
    /// without deadlocking, <see cref="Disposable.IsDisposed"/> becomes <c>true</c>, and subsequent disposal calls
    /// do not re-enter <see cref="AsyncDisposable.DisposeAsyncCore"/>.
    /// </summary>
    [Test]
    public async Task ExceptionInDisposeAsyncCoreTransitionsToDisposedAndPreventsReEntryAsync()
    {
        var enteredCore = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseCore = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var expectedException = new InvalidOperationException("Simulated DisposeAsyncCore failure.");
        var subject = new GatedAsyncDisposable(enteredCore, releaseCore, expectedException);

        var firstDisposeTask = subject.DisposeAsync().AsTask();
        await enteredCore.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var secondDisposeTask = subject.DisposeAsync().AsTask();
        Assert.That(secondDisposeTask.IsCompleted, Is.False);

        releaseCore.SetResult();

        var firstThrown = Assert.ThrowsAsync<InvalidOperationException>(
            async () => await firstDisposeTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false));
        var secondThrown = Assert.ThrowsAsync<InvalidOperationException>(
            async () => await secondDisposeTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false));

        Assert.That(firstThrown, Is.SameAs(expectedException));
        Assert.That(secondThrown, Is.SameAs(expectedException));
        Assert.That(subject.IsDisposed, Is.True);
        Assert.That(subject.IsDisposing, Is.False);

        await subject.DisposeAsync().ConfigureAwait(false);
        subject.Dispose();

        Assert.That(subject.DisposeAsyncCoreEnterCount, Is.EqualTo(1));
        Assert.That(subject.DisposeManagedCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that an exception in synchronous <see cref="Disposable.Dispose(bool)"/> still transitions
    /// <see cref="Disposable.IsDisposed"/> to <c>true</c> and prevents re-entry on subsequent calls.
    /// </summary>
    [Test]
    public async Task ExceptionInSyncDisposeTransitionsToDisposedAndPreventsReEntryAsync()
    {
        var subject = new ThrowingSyncDisposable();

        Assert.Throws<InvalidOperationException>(() => subject.Dispose());

        Assert.That(subject.IsDisposed, Is.True);
        Assert.That(subject.IsDisposing, Is.False);

        subject.Dispose();
        await subject.DisposeAsync().ConfigureAwait(false);

        Assert.That(subject.DisposeManagedCount, Is.EqualTo(1));
        Assert.That(subject.DisposeAsyncCoreEnterCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that calling synchronous <see cref="Disposable.Dispose()"/> before
    /// <see cref="AsyncDisposable.DisposeAsync"/> causes <see cref="AsyncDisposable.DisposeAsync"/> to return
    /// immediately as completed without entering <see cref="AsyncDisposable.DisposeAsyncCore"/>.
    /// </summary>
    [Test]
    public async Task SyncDisposeBeforeDisposeAsyncReturnsCompletedImmediatelyAsync()
    {
        var subject = new CountingAsyncDisposable();

        subject.Dispose();
        Assert.That(subject.IsDisposed, Is.True);

        var valueTask = subject.DisposeAsync();
        Assert.That(valueTask.IsCompletedSuccessfully, Is.True);
        await valueTask.ConfigureAwait(false);

        Assert.That(subject.DisposeManagedCount, Is.EqualTo(1));
        Assert.That(subject.DisposeAsyncCoreEnterCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that repeated <see cref="Disposable.Dispose()"/> and <see cref="AsyncDisposable.DisposeAsync"/> calls
    /// remain idempotent and execute cleanup only once.
    /// </summary>
    [Test]
    public async Task RepeatedDisposeAndDisposeAsyncCallsAreIdempotentAsync()
    {
        var subject = new CountingAsyncDisposable();

        await subject.DisposeAsync().ConfigureAwait(false);
        await subject.DisposeAsync().ConfigureAwait(false);
        subject.Dispose();
        subject.Dispose();

        Assert.That(subject.IsDisposed, Is.True);
        Assert.That(subject.IsDisposing, Is.False);
        Assert.That(subject.DisposeAsyncCoreEnterCount, Is.EqualTo(1));
        Assert.That(subject.DisposeManagedCount, Is.EqualTo(1));
    }

    /// <summary>
    /// Verifies that a concurrent synchronous <see cref="Disposable.Dispose()"/> while
    /// <see cref="AsyncDisposable.DisposeAsync"/> is in-flight does not re-enter <see cref="Disposable.Dispose(bool)"/>
    /// or corrupt the disposal state.
    /// </summary>
    [Test]
    public async Task SyncDisposeDuringInFlightDisposeAsyncDoesNotReEnterDisposeAsync()
    {
        var enteredCore = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseCore = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var subject = new GatedAsyncDisposable(enteredCore, releaseCore);

        var disposeAsyncTask = subject.DisposeAsync().AsTask();
        await enteredCore.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        subject.Dispose();

        Assert.That(subject.IsDisposing, Is.True);
        Assert.That(subject.IsDisposed, Is.False);
        Assert.That(subject.DisposeManagedCount, Is.EqualTo(0));

        releaseCore.SetResult();
        await disposeAsyncTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(subject.IsDisposed, Is.True);
        Assert.That(subject.IsDisposing, Is.False);
        Assert.That(subject.DisposeAsyncCoreEnterCount, Is.EqualTo(1));
        Assert.That(subject.DisposeManagedCount, Is.EqualTo(1));
    }

    private sealed class GatedAsyncDisposable : AsyncDisposable
    {
        private readonly TaskCompletionSource _enteredCore;
        private readonly TaskCompletionSource _releaseCore;
        private readonly Exception? _exceptionToThrow;
        private int _disposeAsyncCoreEnterCount;
        private int _disposeManagedCount;

        public GatedAsyncDisposable(
            TaskCompletionSource enteredCore,
            TaskCompletionSource releaseCore,
            Exception? exceptionToThrow = null)
        {
            this._enteredCore = enteredCore;
            this._releaseCore = releaseCore;
            this._exceptionToThrow = exceptionToThrow;
        }

        public int DisposeAsyncCoreEnterCount => Volatile.Read(ref this._disposeAsyncCoreEnterCount);

        public int DisposeManagedCount => Volatile.Read(ref this._disposeManagedCount);

        protected override async ValueTask DisposeAsyncCore()
        {
            Interlocked.Increment(ref this._disposeAsyncCoreEnterCount);
            this._enteredCore.TrySetResult();
            await this._releaseCore.Task.ConfigureAwait(false);

            if (this._exceptionToThrow is not null)
            {
                throw this._exceptionToThrow;
            }
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                Interlocked.Increment(ref this._disposeManagedCount);
            }

            base.Dispose(disposing);
        }
    }

    private sealed class CountingAsyncDisposable : AsyncDisposable
    {
        private int _disposeAsyncCoreEnterCount;
        private int _disposeManagedCount;

        public int DisposeAsyncCoreEnterCount => Volatile.Read(ref this._disposeAsyncCoreEnterCount);

        public int DisposeManagedCount => Volatile.Read(ref this._disposeManagedCount);

        protected override ValueTask DisposeAsyncCore()
        {
            Interlocked.Increment(ref this._disposeAsyncCoreEnterCount);
            return ValueTask.CompletedTask;
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                Interlocked.Increment(ref this._disposeManagedCount);
            }

            base.Dispose(disposing);
        }
    }

    private sealed class ThrowingSyncDisposable : AsyncDisposable
    {
        private int _disposeAsyncCoreEnterCount;
        private int _disposeManagedCount;

        public int DisposeAsyncCoreEnterCount => Volatile.Read(ref this._disposeAsyncCoreEnterCount);

        public int DisposeManagedCount => Volatile.Read(ref this._disposeManagedCount);

        protected override ValueTask DisposeAsyncCore()
        {
            Interlocked.Increment(ref this._disposeAsyncCoreEnterCount);
            return ValueTask.CompletedTask;
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                Interlocked.Increment(ref this._disposeManagedCount);
                throw new InvalidOperationException("Simulated sync Dispose failure.");
            }

            base.Dispose(disposing);
        }
    }
}
