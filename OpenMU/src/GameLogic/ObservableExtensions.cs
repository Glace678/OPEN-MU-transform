// <copyright file="ObservableExtensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views;

/// <summary>
/// Extensions for <see cref="IObservable"/> objects.
/// </summary>
public static class ObservableExtensions
{
    /// <summary>
    /// Executes the action for all observers of the observable.
    /// </summary>
    /// <typeparam name="TViewPlugIn">The type of the <see cref="IViewPlugIn"/>.</typeparam>
    /// <param name="observable">The observable.</param>
    /// <param name="action">The action.</param>
    /// <param name="includeThis">if set to <c>true</c> the <paramref name="action" /> should be done for <paramref name="observable" /> too.</param>
    public static async ValueTask ForEachWorldObserverAsync<TViewPlugIn>(
        this IObservable observable,
        Func<TViewPlugIn, ValueTask> action,
        bool includeThis)
        where TViewPlugIn : class, IViewPlugIn
    {
        var snapshot = await TryGetObserverSnapshotAsync(observable).ConfigureAwait(false);
        if (snapshot.Length == 0)
        {
            return;
        }

        Task? firstPendingTask = null;
        List<Task>? pendingTasks = null;

        foreach (var observer in snapshot)
        {
            if (!includeThis && observer.Equals(observable))
            {
                continue;
            }

            var pendingTask = InvokeWorldObserverAction(observer, action);
            if (pendingTask is not null)
            {
                AddPendingTask(pendingTask, ref firstPendingTask, ref pendingTasks);
            }
        }

        await AwaitPendingTasksAsync(firstPendingTask, pendingTasks).ConfigureAwait(false);
    }

    /// <summary>
    /// Invokes the view plug in asynchronously and catches possible errors.
    /// </summary>
    /// <typeparam name="TViewPlugIn">The type of the view plug in.</typeparam>
    /// <param name="observer">The observer.</param>
    /// <param name="action">The action.</param>
    public static async ValueTask InvokeViewPlugInAsync<TViewPlugIn>(this IWorldObserver observer, Func<TViewPlugIn, ValueTask> action)
        where TViewPlugIn : class, IViewPlugIn
    {
        if (observer.ViewPlugIns.GetPlugIn<TViewPlugIn>() is { } plugIn)
        {
            try
            {
                await action(plugIn).ConfigureAwait(false);
            }
            catch (InvalidOperationException ex) when (ex.Message.StartsWith("Writing is not allowed after writer was completed"))
            {
                // we can ignore these exceptions. The player got disconnected in the mean time.
            }
            catch (Exception ex)
            {
                observer.Logger.LogError(ex, $"Error when invoking view action of {typeof(TViewPlugIn)}");
            }
        }
    }

    /// <summary>
    /// Gets the observing player with the specified identifier, if found. Otherwise, null.
    /// </summary>
    /// <param name="observable">The observable.</param>
    /// <param name="playerId">The player identifier.</param>
    /// <returns>The observing player with the specified identifier, if found. Otherwise, null.</returns>
    public static ValueTask<Player?> GetObservingPlayerWithIdAsync(this IObservable observable, ushort playerId)
    {
        return observable.GetObservingWithIdAsync<Player>(playerId);
    }

    /// <summary>
    /// Gets the observing player with the specified identifier, if found. Otherwise, null.
    /// </summary>
    /// <typeparam name="TObserving">The type of the observing.</typeparam>
    /// <param name="observable">The observable.</param>
    /// <param name="objectId">The object identifier.</param>
    /// <returns>The observing player with the specified identifier, if found. Otherwise, null.</returns>
    public static async ValueTask<TObserving?> GetObservingWithIdAsync<TObserving>(
        this IObservable observable,
        ushort objectId)
        where TObserving : IWorldObserver, IIdentifiable
    {
        if (observable is Player player)
        {
            return FindObservingWithId<TObserving>(await player.GetObserversAsync().ConfigureAwait(false), objectId);
        }

        if (observable is NonPlayerCharacter npc)
        {
            return FindObservingWithId<TObserving>(await npc.GetObserversAsync().ConfigureAwait(false), objectId);
        }

        using var readerLock = await observable.ObserverLock.ReaderLockAsync().ConfigureAwait(false);
        foreach (var observer in observable.Observers)
        {
            if (observer is TObserving candidate && candidate.Id == objectId)
            {
                return candidate;
            }
        }

        return default;
    }

    /// <summary>
    /// Executes the action for all observing players of the observable.
    /// </summary>
    /// <typeparam name="T">The type of the <see cref="IWorldObserver"/>.</typeparam>
    /// <param name="observable">The observable.</param>
    /// <param name="action">The action.</param>
    /// <param name="includeThis">if set to <c>true</c> the <paramref name="action" /> should be done for <paramref name="observable" /> too.</param>
    public static async ValueTask ForEachObservingAsync<T>(this IObservable observable, Func<T, ValueTask> action, bool includeThis)
        where T : class, IWorldObserver
    {
        var snapshot = await TryGetObserverSnapshotAsync(observable).ConfigureAwait(false);
        if (snapshot.Length == 0)
        {
            return;
        }

        Task? firstPendingTask = null;
        List<Task>? pendingTasks = null;

        foreach (var observer in snapshot)
        {
            if (observer is not T obs || (!includeThis && obs.Equals(observable)))
            {
                continue;
            }

            var pendingTask = InvokeObserverAction(obs, action);
            if (pendingTask is not null)
            {
                AddPendingTask(pendingTask, ref firstPendingTask, ref pendingTasks);
            }
        }

        await AwaitPendingTasksAsync(firstPendingTask, pendingTasks).ConfigureAwait(false);
    }

    /// <summary>
    /// Gets an immutable snapshot of observers for the specified observable, reusing cached snapshots when available.
    /// </summary>
    /// <param name="observable">The observable.</param>
    /// <returns>An array snapshot of observers.</returns>
    internal static ValueTask<IWorldObserver[]> GetObserverSnapshotAsync(IObservable observable)
    {
        if (observable is Player player)
        {
            return player.GetObserversAsync();
        }

        if (observable is NonPlayerCharacter npc)
        {
            return npc.GetObserversAsync();
        }

        return CopyObserversAsync(observable);
    }

    private static async ValueTask<IWorldObserver[]> TryGetObserverSnapshotAsync(IObservable observable)
    {
        try
        {
            return await GetObserverSnapshotAsync(observable).ConfigureAwait(false);
        }
        catch (ObjectDisposedException)
        {
            return [];
        }
    }

    private static Task? InvokeWorldObserverAction<TViewPlugIn>(
        IWorldObserver observer,
        Func<TViewPlugIn, ValueTask> action)
        where TViewPlugIn : class, IViewPlugIn
    {
        try
        {
            var result = observer.InvokeViewPlugInAsync(action);
            if (result.IsCompleted)
            {
#pragma warning disable VSTHRD103 // Guarded by result.IsCompleted; consumes completed ValueTask synchronously.
                result.GetAwaiter().GetResult();
#pragma warning restore VSTHRD103
                return null;
            }

            return AwaitObserverActionAsync(result, observer);
        }
        catch (ObjectDisposedException)
        {
            return null;
        }
        catch (Exception ex)
        {
            observer.Logger?.LogError(ex, "Error when performing action for {0}", observer);
            return null;
        }
    }

    private static Task? InvokeObserverAction<T>(T observer, Func<T, ValueTask> action)
        where T : class, IWorldObserver
    {
        try
        {
            var result = action(observer);
            if (result.IsCompleted)
            {
#pragma warning disable VSTHRD103 // Guarded by result.IsCompleted; consumes completed ValueTask synchronously.
                result.GetAwaiter().GetResult();
#pragma warning restore VSTHRD103
                return null;
            }

            return AwaitObserverActionAsync(result, observer);
        }
        catch (ObjectDisposedException)
        {
            return null;
        }
        catch (Exception ex)
        {
            observer.Logger?.LogError(ex, "Error when performing action for {0}", observer);
            return null;
        }
    }

    private static async Task AwaitObserverActionAsync<T>(ValueTask pendingAction, T observer)
        where T : class, IWorldObserver
    {
        try
        {
            await pendingAction.ConfigureAwait(false);
        }
        catch (ObjectDisposedException)
        {
        }
        catch (Exception ex)
        {
            observer.Logger?.LogError(ex, "Error when performing action for {0}", observer);
        }
    }

    private static void AddPendingTask(Task pendingTask, ref Task? firstPendingTask, ref List<Task>? pendingTasks)
    {
        if (firstPendingTask is null)
        {
            firstPendingTask = pendingTask;
            return;
        }

        pendingTasks ??= [firstPendingTask];
        pendingTasks.Add(pendingTask);
    }

    private static ValueTask AwaitPendingTasksAsync(Task? firstPendingTask, List<Task>? pendingTasks)
    {
        if (pendingTasks is not null)
        {
            return new ValueTask(Task.WhenAll(pendingTasks));
        }

        if (firstPendingTask is not null)
        {
            return new ValueTask(firstPendingTask);
        }

        return ValueTask.CompletedTask;
    }

    private static async ValueTask<IWorldObserver[]> CopyObserversAsync(IObservable observable)
    {
        using var readerLock = await observable.ObserverLock.ReaderLockAsync().ConfigureAwait(false);
        return observable.Observers.Count == 0 ? [] : [.. observable.Observers];
    }

    private static TObserving? FindObservingWithId<TObserving>(IWorldObserver[] snapshot, ushort objectId)
        where TObserving : IWorldObserver, IIdentifiable
    {
        foreach (var observer in snapshot)
        {
            if (observer is TObserving candidate && candidate.Id == objectId)
            {
                return candidate;
            }
        }

        return default;
    }
}
