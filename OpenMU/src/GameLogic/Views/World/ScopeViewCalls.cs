// Stateful view invocation: static callbacks share error handling without allocating a capture per observer.
namespace MUnique.OpenMU.GameLogic.Views.World;

public static class ScopeViewCalls
{
    /// <summary>Invokes an installed view with explicit state and the normal disconnect/error policy.</summary>
    public static async ValueTask InvokeAsync<TView, TState>(
        this IWorldObserver observer, TState state, Func<TView, TState, ValueTask> invoke)
        where TView : class, IViewPlugIn
    {
        if (observer.ViewPlugIns.GetPlugIn<TView>() is not { } view)
        {
            return;
        }

        try
        {
            await invoke(view, state).ConfigureAwait(false);
        }
        catch (InvalidOperationException ex) when (ex.Message.StartsWith("Writing is not allowed after writer was completed"))
        {
            // The receiving connection has already been closed.
        }
        catch (Exception ex)
        {
            observer.Logger.LogError(ex, "Error when invoking view action of {ViewType}", typeof(TView));
        }
    }
}
