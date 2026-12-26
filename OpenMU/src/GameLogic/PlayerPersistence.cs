// <copyright file="PlayerPersistence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Threading;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;

/// <summary>
/// Serializes the context mutations of a <see cref="Player"/> against its progress saves.
/// </summary>
/// <remarks>
/// The periodic progress save (<see cref="PlugIns.PeriodicSaveProgressPlugIn"/>) runs on an
/// independent timer flow. Action handlers mutate tracked entities with plain field/collection
/// writes (e.g. crafting toggling <c>item.ItemOptions</c>) which bypass the persistence context's
/// own lock; if such a mutation runs while <see cref="IContext.SaveChangesAsync"/> enumerates the
/// change tracker, the save throws (collection-modified / DbUpdateConcurrency) and every following
/// save fails too, so the whole session is lost on relog. Serializing the packet handler funnel
/// and the save against each other closes that window. The lock is re-entrant per asynchronous
/// flow, so an inline save inside an already-serialized handler does not deadlock.
/// Enter all participants in ascending state-machine instance order, then their state locks, then a store lock.
/// Await nested work sequentially; parallel children must start from independent execution contexts.
/// </remarks>
internal sealed class PlayerPersistence
{
    private static readonly AsyncLocal<HeldScope?> Held = new();
    private readonly Player _player;
    private readonly AsyncLock _lock = new();
    private int _isEconomyPersistencePending;
    private int _isDisposed;

    private sealed record HeldScope(long Order, HeldScope? Parent)
    {
        public volatile bool Active = true;
    }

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

        if (Volatile.Read(ref this._isDisposed) != 0)
        {
            return false;
        }

        return await this.RunExclusiveAsync(async () =>
        {
            if (Volatile.Read(ref this._isDisposed) != 0)
            {
                return false;
            }

            var saved = await this._player.PersistenceContext.SaveChangesAsync(cancellationToken).ConfigureAwait(false);
            if (saved)
            {
                this.IsEconomyPersistencePending = false;
            }

            return saved;
        }, cancellationToken).ConfigureAwait(false);
    }

    /// <summary>
    /// Disposes the player's persistence context once while holding the persistence lock.
    /// </summary>
    internal async ValueTask DisposeContextAsync()
    {
        if (Volatile.Read(ref this._isDisposed) != 0)
        {
            return;
        }

        var order = this._player.PlayerState.InstanceId;
        if (IsHeld(Held.Value, order))
        {
            this.DisposeContextLocked();
            return;
        }

        using var lease = await this._lock.LockAsync().ConfigureAwait(false);
        this.DisposeContextLocked();
    }

    internal static ValueTask<TResult> RunOrderedExclusiveAsync<TState, TResult>(
        Player a,
        Player b,
        TState state,
        Func<TState, ValueTask<TResult>> operation,
        CancellationToken cancellationToken = default)
    {
        if (ReferenceEquals(a, b))
        {
            return a.RunPersistenceExclusiveAsync(state, operation, cancellationToken);
        }

        var (first, second) = a.PlayerState.InstanceId < b.PlayerState.InstanceId ? (a, b) : (b, a);
        return first.RunPersistenceExclusiveAsync(
            (Second: second, State: state, Operation: operation, CancellationToken: cancellationToken),
            static s => s.Second.RunPersistenceExclusiveAsync(s.State, s.Operation, s.CancellationToken),
            cancellationToken);
    }

    internal static ValueTask<T> RunOrderedExclusiveAsync<T>(Player a, Player b, Func<ValueTask<T>> operation,
        CancellationToken cancellationToken = default)
        => RunOrderedExclusiveAsync(a, b, operation, static op => op(), cancellationToken);

    internal static ValueTask RunOrderedExclusiveAsync(Player a, Player b, Func<ValueTask> operation,
        CancellationToken cancellationToken = default)
        => DiscardAsync(RunOrderedExclusiveAsync(a, b, operation, static op => CompleteAsync(op), cancellationToken));

    public async ValueTask<TResult> RunExclusiveAsync<TState, TResult>(
        TState state,
        Func<TState, ValueTask<TResult>> operation,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (Volatile.Read(ref this._isDisposed) != 0)
        {
            return default!;
        }

        var order = this._player.PlayerState.InstanceId;
        var parent = Held.Value;
        if (IsHeldOrCheckOrder(parent, order))
        {
            return await operation(state).ConfigureAwait(false);
        }

        using var lease = await this._lock.LockAsync(cancellationToken).ConfigureAwait(false);
        if (Volatile.Read(ref this._isDisposed) != 0)
        {
            return default!;
        }

        var scope = new HeldScope(order, parent);
        Held.Value = scope;
        try
        {
            return await operation(state).ConfigureAwait(false);
        }
        finally
        {
            scope.Active = false;
            Held.Value = parent;
        }
    }

    public ValueTask<T> RunExclusiveAsync<T>(Func<ValueTask<T>> operation,
        CancellationToken cancellationToken = default)
        => this.RunExclusiveAsync(operation, static op => op(), cancellationToken);

    public ValueTask RunExclusiveAsync(Func<ValueTask> operation, CancellationToken cancellationToken = default)
        => DiscardAsync(this.RunExclusiveAsync(operation, static op => CompleteAsync(op), cancellationToken));

    private void DisposeContextLocked()
    {
        if (Interlocked.Exchange(ref this._isDisposed, 1) == 0)
        {
            this._player.PersistenceContext.Dispose();
        }
    }

    private static bool IsHeld(HeldScope? scope, long requested)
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

    private static bool IsHeldOrCheckOrder(HeldScope? scope, long requested)
    {
        long greatest = 0;
        for (; scope is not null; scope = scope.Parent)
        {
            if (!scope.Active)
            {
                continue;
            }

            if (scope.Order == requested)
            {
                return true;
            }

            greatest = Math.Max(greatest, scope.Order);
        }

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
}
