// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 接收客户端原生界面的叙事操作。
// StoryPacketHandlerPlugIn 的网络包处理入口
// 将验证过的指令交给 StoryHost 和发布器。
// 客户端包长和操作码不变；不得绕过在线会话。

namespace MUnique.OpenMU.GameServer.Narrative;

using System.Globalization;
using System.Runtime.InteropServices;
using System.Threading;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameServer.MessageHandler;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.PlugIns;

/// <summary>Explicit locale and session negotiation; the game packet loop never waits for narrative IO.</summary>
[PlugIn]
[Guid("237D9703-A689-441E-B684-966F53829294")]
[MinimumClient(6, 0, ClientLanguage.Invariant)]
internal sealed class StoryPacketHandlerPlugIn : IPacketHandlerPlugIn
{
    public byte Key => StoryWire.Code;
    public bool IsEncryptionExpected => false;

    public ValueTask HandlePacketAsync(Player player, Memory<byte> packet)
    {
        if (player is not RemotePlayer p || p.SelectedCharacter is not { } hero || p.CurrentMap == null
            || p.Account == null
            || (p.PlayerState.CurrentState != PlayerState.EnteredWorld
                && p.PlayerState.CurrentState != PlayerState.NpcDialogOpened)
            || !StoryWire.TryRequest(packet.Span, out var id, out var payload)
            || !StoryWire.SplitLocale(payload, out var language, out var command))
        {
            return ValueTask.CompletedTask;
        }

        var root = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        if (string.IsNullOrWhiteSpace(root))
        {
            var disabledLocale = NarrativeLocale.For(language ?? p.Culture.Name);
            return StoryHost.SendAsync(p, id, disabledLocale.Text("host.disabled"));
        }

        var s = StorySession.For(p);
        var state = s.ReadState();
        var l = NarrativeLocale.For(language ?? state.Language ?? p.Culture.Name);
        var (verb, args) = StoryDirector.Split(command);
        if (verb == "classic") return Say(s.TryLeaveClassic(id) ? "host.classic" : "host.slow");
        if (verb is "models" or "reload") return HandleModelsOrReload(p, s, l, id, verb, language, state.Online);
        if (verb is "online" or "offline")
        {
            // Scope and mode are distinct. Changing inference mode never creates a world line implicitly.
            if (!state.Enabled) return Say("host.start");
            var goOnline = verb == "online";
            if (!s.TrySetMode(id, goOnline, language)) return Say("host.slow");
            return Say(goOnline ? "host.online" : "host.offline");
        }

        if (verb is "start" or "new")
        {
            if (!TryParseSelection(p, args, out var candidate)) return Say("host.start");
            if (s.TryBegin(id, true, language) is not { } startRequest) return Say("host.slow");
            return QueueTurn(p, s, root, candidate, id, command, startRequest, false);
        }

        if (!state.Enabled || StoryCapture.World(p, state.Scope, state.Slot, out var founder) is not { } world)
        {
            return Say("host.start");
        }

        if (verb == "audience")
        {
            if (args is not ("on" or "off") || state.Scope == "family") return Say("host.audienceScope");
            var on = args == "on";
            if (!s.TrySetAudience(id, on, language)) return Say("host.slow");
            return Say(on ? "host.audienceOn" : "host.audienceOff");
        }

        if (!TryBeginTurn(p, s, hero.Id, id, verb, args, language, out var request, out var errorKey))
        {
            return Say(errorKey!);
        }

        var target = new TurnTarget(state.Scope, state.Slot, world, founder, false);
        return QueueTurn(p, s, root, target, id, command, request!, false);

        ValueTask Say(string key) => StoryHost.SendAsync(p, id, l.Text(key));
    }

    /// <summary>Uses the player-owned money boundary, shared with trading and purchases.</summary>
    /// <param name="player">The player receiving the reward.</param>
    /// <param name="zen">The awarded amount.</param>
    /// <returns>Whether the existing inventory limit accepted the reward.</returns>
    internal static bool TryGrantStoryMoney(Player player, int zen) => player.TryAddMoney(zen);

    internal static ValueTask QueueTurn(
        RemotePlayer p,
        StorySession s,
        string root,
        string world,
        bool founder,
        uint id,
        string command,
        CancellationTokenSource job,
        bool cue)
    {
        var state = s.ReadState();
        return QueueTurn(p, s, root, new TurnTarget(state.Scope, state.Slot, world, founder, false), id, command, job,
            cue);
    }

    private static ValueTask HandleModelsOrReload(
        RemotePlayer p,
        StorySession s,
        NarrativeLocale l,
        uint id,
        string verb,
        string? language,
        bool online)
    {
        if (verb == "reload" && !StoryCapture.MayReload(p))
        {
            return StoryHost.SendAsync(p, id, l.Text("ui.reloadDenied"));
        }

        if (s.TryBegin(id, false, language) is not { } job)
        {
            return StoryHost.SendAsync(p, id, l.Text("host.slow"));
        }

        if (StoryHost.TryQueue(async () =>
        {
            try
            {
                if (job.IsCancellationRequested || (verb == "reload" && !await p.RunPersistenceExclusiveAsync(
                    () => ValueTask.FromResult(StoryCapture.MayReload(p)), job.Token).ConfigureAwait(false)))
                {
                    return;
                }

                await StoryHost.SendAsync(p, id, StoryHost.Routing(l, online, verb == "reload"), job.Token)
                    .ConfigureAwait(false);
            }
            catch (OperationCanceledException) when (job.IsCancellationRequested)
            {
            }
            finally
            {
                s.Finish(job);
            }
        }))
        {
            return ValueTask.CompletedTask;
        }

        s.Finish(job);
        return StoryHost.SendAsync(p, id, l.Text("host.busy"));
    }

    private static bool TryParseSelection(RemotePlayer p, string args, out TurnTarget target)
    {
        target = default;
        var parts = args.Split(' ', StringSplitOptions.RemoveEmptyEntries);
        var scope = parts.Length == 0 ? "family" : parts[0];
        var slot = 0;
        if (parts.Length > 2
            || (parts.Length == 2 && (!int.TryParse(parts[1], NumberStyles.None, CultureInfo.InvariantCulture, out slot)
                || slot > 7)))
        {
            return false;
        }

        if (StoryCapture.World(p, scope, slot, out var founder) is not { } world)
        {
            return false;
        }

        target = new(scope, slot, world, founder, true);
        return true;
    }

    private static bool TryBeginTurn(
        RemotePlayer p,
        StorySession s,
        Guid heroId,
        uint id,
        string verb,
        string args,
        string? language,
        out CancellationTokenSource? request,
        out string? errorKey)
    {
        if (verb == "perform")
        {
            if (args is not ("nearby" or "party") || p.Party?.PartyMaster != p
                || p.Account!.ChatBanUntil > DateTime.UtcNow)
            {
                request = null;
                errorKey = "host.stageDenied";
                return false;
            }

            var status = s.TryBeginPerform(heroId, id, language, out request);
            if (status == StorySession.StageBeginStatus.Slow)
            {
                errorKey = "host.slow";
                return false;
            }

            if (status == StorySession.StageBeginStatus.Denied || request == null)
            {
                errorKey = "host.stageDenied";
                return false;
            }

            errorKey = null;
            return true;
        }

        request = s.TryBegin(id, false, language);
        errorKey = request == null ? "host.slow" : null;
        return request != null;
    }

    private static ValueTask QueueTurn(
        RemotePlayer p,
        StorySession s,
        string root,
        TurnTarget target,
        uint id,
        string command,
        CancellationTokenSource job,
        bool cue)
    {
        var state = s.ReadState();
        var view = StoryCapture.Snapshot(p, s, target.Founder);
        var online = target.IsSelect
            ? (s.IsSelected(view.Character, target.Scope, target.Slot) && state.Online)
            : state.Online;
        if (command.StartsWith("talk ", StringComparison.OrdinalIgnoreCase)
            && online
            && view.Speakers.Any(x => x.Companion))
        {
            view = view with { PermitInterjection = s.MayInterject() };
        }

        var context = new TurnContext(
            p,
            s,
            root,
            target,
            view,
            p.CurrentMap,
            online,
            state.NativePanel,
            id,
            command,
            job,
            s.LifecycleToken,
            cue);
        if (!StoryHost.TryQueue(() => ExecuteTurnAsync(context)))
        {
            s.Finish(job);
            return cue ? ValueTask.CompletedTask : StoryHost.SendAsync(p, id, view.Locale.Text("host.busy"));
        }

        return ValueTask.CompletedTask;
    }

    private static async Task ExecuteTurnAsync(TurnContext context)
    {
        try
        {
            Func<ValueTask<CombatSample?>>? confirmSelection = context.Target.IsSelect
                ? () => ConfirmSelectionAsync(context)
                : null;
            var result = await StoryHost.RunAsync(
                context.Root,
                context.Target.World,
                context.View,
                context.Command,
                context.Online,
                () => AuthorizedAsync(context),
                context.Job.Token,
                confirmSelection).ConfigureAwait(false);
            if (!await SettleAndAuthorizeAsync(context, result).ConfigureAwait(false))
            {
                return;
            }

            await DeliverTurnAsync(context, result).ConfigureAwait(false);
        }
        catch (OperationCanceledException) when (context.Job.IsCancellationRequested)
        {
        }
        catch (Exception ex)
        {
            Microsoft.Extensions.Logging.LoggerExtensions.LogWarning(
                context.Player.Logger,
                "Narrative request failed ({ErrorType}).",
                ex.GetType().Name);
            if (!context.Cue && !context.Job.IsCancellationRequested)
            {
                await StoryHost.SendAsync(
                    context.Player,
                    context.RequestId,
                    context.View.Locale.Text("host.error"),
                    context.Job.Token).ConfigureAwait(false);
            }
        }
        finally
        {
            context.Session.Finish(context.Job);
        }
    }

    private static ValueTask<CombatSample?> ConfirmSelectionAsync(TurnContext context)
    {
        return context.Player.RunPersistenceExclusiveAsync(() =>
        {
            if (!IsTurnAuthorized(context, context.Job.Token, requireSelected: false))
            {
                return ValueTask.FromResult<CombatSample?>(null);
            }

            var sample = context.Session.SelectAndSample(
                context.View.Character,
                context.Target.Scope,
                context.Target.Slot);
            context.MarkSelected(context.Session.LifecycleToken);
            return ValueTask.FromResult<CombatSample?>(sample);
        }, context.Job.Token);
    }

    private static async ValueTask<bool> SettleAndAuthorizeAsync(TurnContext context, StoryHost.Result result)
    {
        if (result.PendingRewardSeals <= 0)
        {
            return await AuthorizedAsync(context).ConfigureAwait(false);
        }

        var status = await StoryHost.SettlePendingRewardsAsync(
            context.Root,
            context.Target.World,
            context.View.Character,
            result.Edition,
            result.Revision,
            seals => TryGrantRewardsAuthorizedAsync(context, seals),
            context.Job.Token).ConfigureAwait(false);
        if (status == StoryHost.SettlementStatus.Unauthorized)
        {
            return false;
        }

        return status == StoryHost.SettlementStatus.Paid
            || await AuthorizedAsync(context).ConfigureAwait(false);
    }

    private static async Task DeliverTurnAsync(TurnContext context, StoryHost.Result result)
    {
        var reply = result.Performance;
        if (reply.PublicPerformance)
        {
            await StoryStage.DeliverAsync(
                context.Player,
                context.View,
                context.Target.World,
                StoryDirector.Split(context.Command).Args,
                reply.Text,
                context.Job.Token).ConfigureAwait(false);
        }
        else if (reply.Act is "escort" or "hold")
        {
            await context.Player.RunPersistenceExclusiveAsync(() =>
            {
                StoryHost.SignalCompanion(context.Player, context.View, reply.Act);
                return ValueTask.CompletedTask;
            }, context.Job.Token).ConfigureAwait(false);
        }

        var playerText = string.IsNullOrEmpty(reply.PrivateNotice)
            ? reply.Text
            : reply.Text + "\n\n" + reply.PrivateNotice;
        await StoryHost.SendAsync(
            context.Player,
            context.RequestId,
            playerText,
            context.Job.Token,
            context.Cue,
            context.NativePanel ? reply.Panel : null).ConfigureAwait(false);
        if (result.Background is { } work && context.Online && context.Session.Online)
        {
            var lifecycle = context.LifecycleToken;
            StoryHost.TryQueueReflection(
                work,
                () => AuthorizedAsync(context, lifecycle),
                lifecycle,
                context.Player.Logger);
        }
    }

    private static bool IsTurnAuthorized(TurnContext context, CancellationToken ct, bool requireSelected)
    {
        var player = context.Player;
        if (ct.IsCancellationRequested
            || player.Connection is not { Connected: true }
            || player.SelectedCharacter?.Id != context.View.Character
            || player.CurrentMap != context.Map)
        {
            return false;
        }

        if (requireSelected
            && !context.Session.IsSelected(context.View.Character, context.Target.Scope, context.Target.Slot))
        {
            return false;
        }

        return StoryCapture.World(player, context.Target.Scope, context.Target.Slot, out var mustDirect)
            == context.Target.World
            && mustDirect == context.View.CanDirect;
    }

    private static ValueTask<bool> AuthorizedAsync(TurnContext context)
        => AuthorizedAsync(context, context.Job.Token);

    private static ValueTask<bool> AuthorizedAsync(TurnContext context, CancellationToken ct)
        => context.Player.RunPersistenceExclusiveAsync(
            () => ValueTask.FromResult(IsTurnAuthorized(context, ct, context.Selected)),
            ct);

    private static ValueTask<bool> TryGrantRewardsAuthorizedAsync(TurnContext context, int seals)
    {
        if (seals <= 0)
        {
            return ValueTask.FromResult(false);
        }

        return context.Player.RunPersistenceExclusiveAsync(async () =>
        {
            if (!IsTurnAuthorized(context, context.Job.Token, context.Selected))
            {
                return false;
            }

            await GrantRewardsAsync(context.Player, seals).ConfigureAwait(false);
            return true;
        }, context.Job.Token);
    }

    private static async ValueTask GrantRewardsAsync(RemotePlayer player, int seals)
    {
        var rawLevel = (int)(player.Attributes?[MUnique.OpenMU.GameLogic.Attributes.Stats.Level] ?? 1f);
        var level = Math.Clamp(rawLevel, 1, 400);
        var zen = (int)Math.Clamp(Math.Clamp(level * 250L, 500L, 50_000L) * seals, 0L, int.MaxValue);
        if (TryGrantStoryMoney(player, zen))
        {
            await player.InvokeViewPlugInAsync<MUnique.OpenMU.GameLogic.Views.Inventory.IUpdateMoneyPlugIn>(
                v => v.UpdateMoneyAsync()).ConfigureAwait(false);
        }

        if (player.Attributes != null)
        {
            var experience = (int)Math.Clamp(Math.Clamp(level * 120L, 200L, 25_000L) * seals, 0L, int.MaxValue);
            await player.AddExperienceAsync(experience, null).ConfigureAwait(false);
        }
    }

    private readonly record struct TurnTarget(string Scope, int Slot, string World, bool Founder, bool IsSelect);

    private sealed class TurnContext(
        RemotePlayer player,
        StorySession session,
        string root,
        TurnTarget target,
        StoryView view,
        GameMap? map,
        bool online,
        bool nativePanel,
        uint requestId,
        string command,
        CancellationTokenSource job,
        CancellationToken lifecycleToken,
        bool cue)
    {
        internal RemotePlayer Player { get; } = player;
        internal StorySession Session { get; } = session;
        internal string Root { get; } = root;
        internal TurnTarget Target { get; } = target;
        internal StoryView View { get; } = view;
        internal GameMap? Map { get; } = map;
        internal bool Online { get; } = online;
        internal bool NativePanel { get; } = nativePanel;
        internal uint RequestId { get; } = requestId;
        internal string Command { get; } = command;
        internal CancellationTokenSource Job { get; } = job;
        internal bool Cue { get; } = cue;
        internal bool Selected { get; private set; } = !target.IsSelect;
        internal CancellationToken LifecycleToken { get; private set; } = lifecycleToken;

        internal void MarkSelected(CancellationToken lifecycleToken)
        {
            this.Selected = true;
            this.LifecycleToken = lifecycleToken;
        }
    }
}
