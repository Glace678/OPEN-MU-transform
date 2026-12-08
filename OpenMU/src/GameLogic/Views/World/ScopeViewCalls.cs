// <copyright file="ScopeViewCalls.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Stateful view invocation: static callbacks share error handling without allocating a capture per observer.
namespace MUnique.OpenMU.GameLogic.Views.World;

/// <summary>World-view dispatch helpers that pass state without per-invocation closures.</summary>
public static class ScopeViewCalls
{
    private const string ClosedWriter = "Writing is not allowed after writer was completed";

    /// <summary>Gets the obsolete scope recipient in this callback, if it crossed a map/clear barrier.</summary>
    public static IWorldObserver? StaleRecipient => ScopeWriteFence.StaleRecipient;

    /// <summary>Returns a stable one-entity input for async fan-out to multiple views.</summary>
    public static IReadOnlyList<T> One<T>(T value)
        where T : class => ScopeSingleton<T>.Of(value);

    /// <summary>Invokes an installed view with explicit state and the normal disconnect/error policy.</summary>
    public static async ValueTask InvokeAsync<TView, TState>(
        this IWorldObserver observer,
        TState state,
        Func<TView, TState, ValueTask> invoke)
        where TView : class, IViewPlugIn
    {
        if (ReferenceEquals(StaleRecipient, observer)
            || (observer is Player player && !player.PlayerState.CurrentState.IsConnectedOrInWorld())
            || observer.ViewPlugIns.GetPlugIn<TView>() is not { } view)
        {
            return;
        }

        try
        {
            await invoke(view, state).ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            // Disconnecting or shutting down while flushing view output.
        }
        catch (ObjectDisposedException)
        {
            // Underlying connection or player resources were already disposed.
        }
        catch (InvalidOperationException ex) when (ex.Message.StartsWith(ClosedWriter, StringComparison.Ordinal))
        {
            // The receiving connection has already been closed.
        }
        catch (Exception ex)
        {
            observer.Logger.LogError(ex, "Error when invoking view action of {ViewType}", typeof(TView));
        }
    }

    private static bool IsConnectedOrInWorld(this State currentState)
        => currentState != PlayerState.Disconnected && currentState != PlayerState.Finished;
}
