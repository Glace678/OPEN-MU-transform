// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 向允许的频道投放故事演出。
// StoryStage 的演出投递入口
// 配合角色名、受众与语音视角进行投递。
// 私聊、附近频道与队伍的同意和范围不可混淆。

namespace MUnique.OpenMU.GameServer.Narrative;

using System.ComponentModel;
using System.Threading;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameServer.RemoteView;

/// <summary>Deliver a finite, explicitly staged bot line through the native nearby/party chat view, not player chat commands.</summary>
internal static class StoryStage
{
    private const int MaxRecipients = 24;
    private const int StageRange = 8;

    internal static async Task DeliverAsync(RemotePlayer leader, StoryView view, string world, string channel,
        string prose, CancellationToken ct)
    {
        if (channel is not ("party" or "nearby")) return;
        var stage = await leader.RunPersistenceExclusiveAsync(() =>
        {
            if (leader.SelectedCharacter?.Id != view.Character || leader.Party is not { } party
                || party.PartyMaster != leader
                || leader.CurrentMap is not { } map || leader.Account?.ChatBanUntil > DateTime.UtcNow
                || !StorySession.Find(leader, out var session) || session is null || !session.Hears(view.Character)
                || StoryCapture.World(leader, session.Scope, session.Slot, out _) != world)
                return ValueTask.FromResult<Stage?>(null);
            var key = view.Speakers.FirstOrDefault(s => s.Companion)?.Key;
            var bot = party.PartyList.OfType<BotPlayer>().FirstOrDefault(b => b.CurrentMap == map && b.GetDistanceTo(
                leader) <= StageRange
                && b.SelectedCharacter is { } ch && "bot:" + ch.Id.ToString("N") == key);
            if (bot is null || bot.Account?.ChatBanUntil > DateTime.UtcNow) return ValueTask.FromResult<Stage?>(null);
            // Prefixes have protocol semantics in native chat; the adapter, not the model, chooses the channel.
            var line = (channel == "party" ? "~" : string.Empty) + view.Locale.Text(
                "host.stageTag") + " " + NarrativeText.Limit(prose.Split('\n')[0], 80);
            var moderation = new CancelEventArgs();
            leader.GameContext.PlugInManager.GetPlugInPoint<IChatMessageReceivedPlugIn>()?.ChatMessageReceived(leader,
                line, moderation);
            if (moderation.Cancel) return ValueTask.FromResult<Stage?>(null);
            var candidates = channel == "party" ? party.PartyList.OfType<RemotePlayer>() : map.GetAttackablesInRange(
                bot.Position, StageRange).OfType<RemotePlayer>();
            return ValueTask.FromResult<Stage?>(new(party, map, bot.Position, bot.Name, line, candidates.Where(p
                => p.SelectedCharacter is { } h && StorySession.Find(p, out var s) && s!.Hears(h.Id)).ToArray()));
        }, ct).ConfigureAwait(false);
        if (stage == null) return;
        var deliveredCount = 0;
        for (var i = 0; i < stage.Players.Length && deliveredCount < MaxRecipients; i++)
        {
            ct.ThrowIfCancellationRequested();
            if (await TryDeliverToRecipientAsync(leader, stage.Players[i], stage, world, channel, ct)
                .ConfigureAwait(false))
            {
                deliveredCount++;
            }
        }
    }

    private static async Task<bool> TryDeliverToRecipientAsync(RemotePlayer leader, RemotePlayer receiver, Stage stage,
        string world, string channel, CancellationToken ct)
    {
        try
        {
            // No nested locks: release the leader before entering a recipient's player context.
            var accepted = await receiver.RunPersistenceExclusiveAsync(
                () => ValueTask.FromResult(IsEligibleRecipient(receiver, stage, world, channel)), ct)
                .ConfigureAwait(false);
            if (!accepted) return false;
            var messageType = channel == "party" ? ChatMessageType.Party : ChatMessageType.Normal;
            await receiver.InvokeViewPlugInAsync<IChatViewPlugIn>(
                p => p.ChatMessageAsync(stage.Line, stage.Speaker, messageType)).ConfigureAwait(false);
            return true;
        }
        catch (OperationCanceledException) when (ct.IsCancellationRequested)
        {
            throw;
        }
        catch (Exception ex)
        {
            Microsoft.Extensions.Logging.LoggerExtensions.LogWarning(
                leader.Logger,
                "Narrative stage delivery to recipient failed ({ErrorType}).",
                ex.GetType().Name);
            return false;
        }
    }

    private static bool IsEligibleRecipient(RemotePlayer receiver, Stage stage, string world, string channel)
    {
        if (receiver.Connection is not { Connected: true }
            || receiver.PlayerState.CurrentState != PlayerState.EnteredWorld
            || receiver.SelectedCharacter is not { } hero)
        {
            return false;
        }

        if (!StorySession.Find(receiver, out var session) || session is null
            || StoryCapture.World(receiver, session.Scope, session.Slot, out _) != world)
        {
            return false;
        }

        var inScope = channel == "party"
            ? receiver.Party == stage.Party
            : receiver.CurrentMap == stage.Map && receiver.GetDistanceTo(stage.Position) <= StageRange;
        return inScope && session.TryStage(hero.Id, true);
    }

    private sealed record Stage(Party Party, GameMap Map, MUnique.OpenMU.Pathfinding.Point Position, string Speaker,
        string Line, RemotePlayer[] Players);
}
