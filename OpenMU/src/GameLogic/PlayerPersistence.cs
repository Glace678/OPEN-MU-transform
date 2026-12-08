// <copyright file="PlayerPersistence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Runtime.ExceptionServices;
using System.Threading;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;

/// <summary>
/// Serializes the context mutations of a <see cref="Player"/> against its progress saves.
/// </summary>
/// <remarks>
/// Enter all participants in ascending state-machine instance order, then their state locks, then a store lock.
/// Nested out-of-order callers can either reject recoverably via <see cref="TryRunOrderedExclusiveAsync"/> or
/// schedule post-release work via <see cref="DeferAfterRelease"/>.
/// </remarks>
internal sealed class PlayerPersistence
{
    private static readonly AsyncLocal<HeldScope?> Held = new();
    private readonly Player _player;
    private readonly AsyncLock _lock = new();
    private int _isEconomyPersistencePending;

    /// <summary>
    /// Initializes a new instance of the <see cref="PlayerPersistence"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public PlayerPersistence(Player player)
    {
        this._player = player;
    }

    /// <summary>
    /// Gets or sets a value indicating whether economy persistence is pending retry.
    /// </summary>
    public bool IsEconomyPersistencePending
    {
        get => Volatile.Read(ref this._isEconomyPersistencePending) != 0;
        set => Volatile.Write(ref this._isEconomyPersistencePending, value ? 1 : 0);
    }

    /// <summary>
    /// Gets a value indicating whether the current asynchronous execution flow holds any persistence scope.
    /// </summary>
    internal static bool HasActiveScope => FindOutermostActive(Held.Value) is not null;

    /// <summary>
    /// Saves the progress of the player.
    /// </summary>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>Success of the save operation.</returns>
    public async ValueTask<bool> SaveProgressAsync(CancellationToken cancellationToken = default)
    {
        if (this._player.IsTemplatePlayer)
        {
            return true;
        }

        return await this.RunExclusiveAsync(
            async () =>
            {
                var saved = await this._player.PersistenceContext.SaveChangesAsync(cancellationToken)
                    .ConfigureAwait(false);
                if (saved)
                {
                    this.IsEconomyPersistencePending = false;
                }

                return saved;
            },
            cancellationToken).ConfigureAwait(false);
    }

    /// <summary>
    /// Runs the operation exclusively for this player, draining any post-release continuations once the outermost
    /// persistence lock on the current asynchronous flow has been released.
    /// </summary>
    /// <typeparam name="T">The result type.</typeparam>
    /// <param name="operation">The operation to execute.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The operation result.</returns>
    public async ValueTask<T> RunExclusiveAsync<T>(
        Func<ValueTask<T>> operation,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var order = this._player.PlayerState.InstanceId;
        var parent = Held.Value;
        if (IsHeldOrCheckOrder(parent, order))
        {
            return await operation().ConfigureAwait(false);
        }

        T result = default!;
        ExceptionDispatchInfo? primaryException = null;
        HeldScope? completedRoot = null;
        using (await this._lock.LockAsync(cancellationToken).ConfigureAwait(false))
        {
            var scope = new HeldScope(order, parent);
            Held.Value = scope;
            try
            {
                result = await operation().ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                primaryException = ExceptionDispatchInfo.Capture(ex);
            }
            finally
            {
                scope.Active = false;
                Held.Value = parent;
                if (FindOutermostActive(parent) is { } outerRoot)
                {
                    scope.TransferDeferredTo(outerRoot);
                }
                else
                {
                    completedRoot = scope;
                }
            }
        }

        if (completedRoot is not null)
        {
            await this.DrainDeferredAsync(completedRoot, primaryException is not null).ConfigureAwait(false);
        }

        primaryException?.Throw();
        return result;
    }

    /// <summary>
    /// Runs the operation exclusively for this player.
    /// </summary>
    /// <param name="operation">The operation to execute.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>A task representing the asynchronous operation.</returns>
    public ValueTask RunExclusiveAsync(Func<ValueTask> operation, CancellationToken cancellationToken = default)
        => DiscardAsync(this.RunExclusiveAsync(() => CompleteAsync(operation), cancellationToken));

    /// <summary>
    /// Tries to run an exclusive operation for this player without violating the ascending persistence lock order.
    /// </summary>
    /// <param name="operation">The operation to execute.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>
    /// <see langword="true"/> if the operation executed; <see langword="false"/> if rejected by lock order.
    /// </returns>
    public async ValueTask<bool> TryRunExclusiveAsync(
        Func<ValueTask> operation,
        CancellationToken cancellationToken = default)
    {
        if (!CanEnter(Held.Value, this._player.PlayerState.InstanceId))
        {
            return false;
        }

        await this.RunExclusiveAsync(operation, cancellationToken).ConfigureAwait(false);
        return true;
    }

    /// <summary>
    /// Schedules <paramref name="callback"/> to run immediately after the outermost active persistence scope on the
    /// current asynchronous flow releases its lock.
    /// </summary>
    /// <param name="callback">The post-release continuation.</param>
    /// <returns>
    /// <see langword="true"/> if queued onto an active scope; <see langword="false"/> if no scope is active.
    /// </returns>
    internal static bool DeferAfterRelease(Func<ValueTask> callback)
    {
        ArgumentNullException.ThrowIfNull(callback);
        if (FindOutermostActive(Held.Value) is not { } root)
        {
            return false;
        }

        root.EnqueueDeferred(callback);
        return true;
    }

    /// <summary>
    /// Runs <paramref name="callback"/> immediately if no persistence scope is held, or defers it until the outermost
    /// active persistence scope releases its lock.
    /// </summary>
    /// <param name="callback">The continuation to run outside persistence locks.</param>
    /// <returns>A value task that completes immediately if deferred or when direct execution finishes.</returns>
    internal static ValueTask RunAfterReleaseAsync(Func<ValueTask> callback)
        => DeferAfterRelease(callback) ? ValueTask.CompletedTask : callback();

    internal static ValueTask<T> RunOrderedExclusiveAsync<T>(
        Player a,
        Player b,
        Func<ValueTask<T>> operation,
        CancellationToken cancellationToken = default)
    {
        if (ReferenceEquals(a, b))
        {
            return a.RunPersistenceExclusiveAsync(operation, cancellationToken);
        }

        var (first, second) = a.PlayerState.InstanceId < b.PlayerState.InstanceId ? (a, b) : (b, a);
        return first.RunPersistenceExclusiveAsync(
            () => second.RunPersistenceExclusiveAsync(operation, cancellationToken),
            cancellationToken);
    }

    internal static ValueTask RunOrderedExclusiveAsync(
        Player a,
        Player b,
        Func<ValueTask> operation,
        CancellationToken cancellationToken = default)
        => DiscardAsync(RunOrderedExclusiveAsync(a, b, () => CompleteAsync(operation), cancellationToken));

    internal static async ValueTask<(bool Executed, T? Result)> TryRunOrderedExclusiveAsync<T>(
        Player a,
        Player b,
        Func<ValueTask<T>> operation,
        CancellationToken cancellationToken = default)
    {
        if (!CanEnterOrdered(Held.Value, a, b))
        {
            return (false, default);
        }

        var value = await RunOrderedExclusiveAsync(a, b, operation, cancellationToken).ConfigureAwait(false);
        return (true, value);
    }

    internal static async ValueTask<bool> TryRunOrderedExclusiveAsync(
        Player a,
        Player b,
        Func<ValueTask> operation,
        CancellationToken cancellationToken = default)
    {
        if (!CanEnterOrdered(Held.Value, a, b))
        {
            return false;
        }

        await RunOrderedExclusiveAsync(a, b, operation, cancellationToken).ConfigureAwait(false);
        return true;
    }

    private static bool CanEnterOrdered(HeldScope? current, Player a, Player b)
    {
        if (ReferenceEquals(a, b))
        {
            return CanEnter(current, a.PlayerState.InstanceId);
        }

        var firstOrder = Math.Min(a.PlayerState.InstanceId, b.PlayerState.InstanceId);
        var secondOrder = Math.Max(a.PlayerState.InstanceId, b.PlayerState.InstanceId);
        return CanEnter(current, firstOrder)
            && (IsOrderHeld(current, secondOrder) || secondOrder > Math.Max(GreatestHeldOrder(current), firstOrder));
    }

    private static bool CanEnter(HeldScope? scope, long requested)
        => IsOrderHeld(scope, requested) || requested > GreatestHeldOrder(scope);

    private static bool IsOrderHeld(HeldScope? scope, long requested)
    {
        for (; scope is not null; scope = scope.Parent)
        {
            if (scope.Active && scope.Order == requested)
            {
                return true;
            }
        }

        return false;
    }

    private static long GreatestHeldOrder(HeldScope? scope)
    {
        long greatest = 0;
        for (; scope is not null; scope = scope.Parent)
        {
            if (scope.Active && scope.Order > greatest)
            {
                greatest = scope.Order;
            }
        }

        return greatest;
    }

    private static HeldScope? FindOutermostActive(HeldScope? scope)
    {
        HeldScope? outermost = null;
        for (; scope is not null; scope = scope.Parent)
        {
            if (scope.Active)
            {
                outermost = scope;
            }
        }

        return outermost;
    }

    private static bool IsHeldOrCheckOrder(HeldScope? scope, long requested)
    {
        if (IsOrderHeld(scope, requested))
        {
            return true;
        }

        var greatest = GreatestHeldOrder(scope);
        if (requested < greatest)
        {
            throw new InvalidOperationException($"Persistence scope {requested} cannot follow {greatest}.");
        }

        return false;
    }

    private static async ValueTask<bool> CompleteAsync(Func<ValueTask> operation)
    {
        await operation().ConfigureAwait(false);
        return true;
    }

    private static async ValueTask DiscardAsync(ValueTask<bool> operation)
    {
        await operation.ConfigureAwait(false);
    }

    private async ValueTask DrainDeferredAsync(HeldScope completedRoot, bool suppressExceptions)
    {
        ExceptionDispatchInfo? firstDeferredException = null;
        while (completedRoot.TryDequeueDeferred(out var callback))
        {
            try
            {
                await callback().ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                if (suppressExceptions || firstDeferredException is not null)
                {
                    this._player.Logger.LogError(ex, "Deferred post-persistence action failed.");
                }
                else
                {
                    firstDeferredException = ExceptionDispatchInfo.Capture(ex);
                }
            }
        }

        firstDeferredException?.Throw();
    }

    private sealed record HeldScope(long Order, HeldScope? Parent)
    {
        private Queue<Func<ValueTask>>? _deferred;
        private int _active = 1;

        public bool Active
        {
            get => Volatile.Read(ref this._active) != 0;
            set => Volatile.Write(ref this._active, value ? 1 : 0);
        }

        public void EnqueueDeferred(Func<ValueTask> callback)
        {
            lock (this)
            {
                (this._deferred ??= new()).Enqueue(callback);
            }
        }

        public bool TryDequeueDeferred(out Func<ValueTask> callback)
        {
            lock (this)
            {
                if (this._deferred is { Count: > 0 } queue)
                {
                    callback = queue.Dequeue();
                    return true;
                }

                callback = null!;
                return false;
            }
        }

        public void TransferDeferredTo(HeldScope target)
        {
            Queue<Func<ValueTask>>? pending;
            lock (this)
            {
                pending = this._deferred;
                this._deferred = null;
            }

            if (pending is null)
            {
                return;
            }

            while (pending.TryDequeue(out var callback))
            {
                target.EnqueueDeferred(callback);
            }
        }
    }
}
