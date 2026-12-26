// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 发送故事提示并约束主动通知。
// StoryCue 的提示入口
// 聚合 StorySession 的在线战斗近况。
// 保持提示冷却与当前玩家会话检查。

namespace MUnique.OpenMU.GameServer.Narrative;

using System.Threading;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameServer.RemoteView;

/// <summary>One suspended timer per qualifying burst, never one job per hit; no database calls until combat quiets.</summary>
internal static class StoryCue
{
    private static readonly TimeSpan DefaultStepDelay = TimeSpan.FromSeconds(3);

    internal static void Arm(
        RemotePlayer player,
        StorySession session,
        Guid hero,
        CancellationToken cancellationToken,
        long generation)
    {
        // The execution context may contain a reentrant player lock. Do not copy it to an asynchronous timer.
        using (ExecutionContext.SuppressFlow())
        {
            _ = Task.Run(() => RunAsync(player, session, hero, cancellationToken, generation));
        }
    }

    internal static async Task RunAsync(
        RemotePlayer player,
        StorySession session,
        Guid hero,
        CancellationToken cancellationToken,
        long generation,
        TimeSpan? stepDelay = null)
    {
        var delay = stepDelay ?? DefaultStepDelay;
        try
        {
            for (int i = 0; i < 5; i++)
            {
                await Task.Delay(delay, cancellationToken).ConfigureAwait(false);
                if (!session.Quiet)
                {
                    continue;
                }

                await QueueAftermathAsync(player, session, hero, cancellationToken).ConfigureAwait(false);
                break;
            }
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
        }
        catch (Exception ex)
        {
            System.Diagnostics.Trace.TraceWarning("Narrative cue cancelled: {0}", ex.GetType().Name);
        }
        finally
        {
            session.Disarm(generation);
        }
    }

    private static ValueTask QueueAftermathAsync(
        RemotePlayer player,
        StorySession session,
        Guid hero,
        CancellationToken cancellationToken)
    {
        return player.RunPersistenceExclusiveAsync(() =>
        {
            var root = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
            if (cancellationToken.IsCancellationRequested
                || string.IsNullOrWhiteSpace(root)
                || player.SelectedCharacter?.Id != hero
                || player.CurrentMap == null
                || player.PlayerState.CurrentState != PlayerState.EnteredWorld
                || StoryCapture.World(player, session.Scope, session.Slot, out var founder) is not { } world
                || session.BeginCue(hero, out var id) is not { } request)
            {
                return ValueTask.CompletedTask;
            }

            return StoryPacketHandlerPlugIn.QueueTurn(
                player,
                session,
                root,
                world,
                founder,
                id,
                "aftermath",
                request,
                true);
        }, cancellationToken);
    }
}
