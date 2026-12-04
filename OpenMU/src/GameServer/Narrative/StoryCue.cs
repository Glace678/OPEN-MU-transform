// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameServer.Narrative;

using System.Threading;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameServer.RemoteView;

/// <summary>One suspended timer per qualifying burst, never one job per hit; no database calls until combat quiets.</summary>
internal static class StoryCue
{
    internal static void Arm(RemotePlayer player, StorySession session, Guid hero)
    {
        // The execution context may contain a reentrant player lock. Do not copy it to an asynchronous timer.
        using (ExecutionContext.SuppressFlow()) _ = Task.Run(async () =>
        {
            try
            {
                for (int i = 0; i < 5; i++)
                {
                    await Task.Delay(TimeSpan.FromSeconds(3)).ConfigureAwait(false);
                    if (!session.Quiet) continue;
                    await player.RunPersistenceExclusiveAsync(() =>
                    {
                        var root = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
                        if (string.IsNullOrWhiteSpace(root) || player.SelectedCharacter?.Id != hero || player.CurrentMap == null ||
                            player.PlayerState.CurrentState != PlayerState.EnteredWorld ||
                            StoryCapture.World(player, session.Scope, session.Slot, out var founder) is not { } world ||
                            session.BeginCue(hero, out var id) is not { } request) return ValueTask.CompletedTask;
                        return StoryPacketHandlerPlugIn.QueueTurn(player, session, root, world, founder, id, "aftermath", request, true);
                    }).ConfigureAwait(false);
                    break;
                }
            }
            catch (Exception ex) { System.Diagnostics.Trace.TraceWarning("Narrative cue cancelled: {0}", ex.GetType().Name); }
            finally { session.Disarm(); }
        });
    }
}
