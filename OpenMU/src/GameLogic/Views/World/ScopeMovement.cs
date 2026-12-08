// <copyright file="ScopeMovement.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Movement snapshots never retain a target lock across view callbacks.
// A recipient entering on this very teleport already received a scope row in the committed delta.
namespace MUnique.OpenMU.GameLogic.Views.World;

using MUnique.OpenMU.GameLogic.NPC;

internal static class ScopeMovement
{
    internal static async ValueTask SendAsync(
        IObservable source,
        ILocateable entity,
        MoveType move,
        HashSet<IWorldObserver>? arrivals)
    {
        IWorldObserver[] snapshot;
        try
        {
            snapshot = await SnapshotAsync(source).ConfigureAwait(false);
        }
        catch (ObjectDisposedException)
        {
            return;
        }

        foreach (var viewer in snapshot)
        {
            if (viewer is Player recipient && entity.CurrentMap is { } map && recipient.CurrentMap != map)
            {
                continue;
            }

            try
            {
                await viewer.InvokeAsync<IObjectMovedPlugIn, (ILocateable Entity, MoveType Move, bool New)>(
                    (entity, move, arrivals?.Contains(viewer) == true),
                    static (view, state) => state.New
                        ? view.EnteredByTeleportAsync(state.Entity)
                        : view.ObjectMovedAsync(state.Entity, state.Move)).ConfigureAwait(false);
            }
            catch (ObjectDisposedException)
            {
                // Disconnected between snapshot and lookup.
            }
            catch (Exception ex)
            {
                viewer.Logger.LogError(ex, "Error looking up movement view");
            }
        }
    }

    private static async ValueTask<IWorldObserver[]> SnapshotAsync(IObservable source)
    {
        if (source is NonPlayerCharacter npc)
        {
            return await npc.GetObserversAsync().ConfigureAwait(false);
        }

        using var guard = await source.ObserverLock.ReaderLockAsync().ConfigureAwait(false);
        return source.Observers.Count == 0 ? [] : [.. source.Observers];
    }
}
