// <copyright file="StoryPacketHandlerPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 接收客户端原生界面的叙事操作。
// StoryPacketHandlerPlugIn 的网络包处理入口
// 将验证过的指令交给 StoryHost 和发布器。
// 客户端包长和操作码不变；不得绕过在线会话，取消异常须静默收束。

namespace MUnique.OpenMU.GameServer.Narrative;

using System.Globalization;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameServer.MessageHandler;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Explicit locale and session negotiation; the game packet loop never waits for narrative IO.
/// </summary>
[PlugIn]
[Guid("237D9703-A689-441E-B684-966F53829294")]
[MinimumClient(6, 0, ClientLanguage.Invariant)]
internal sealed class StoryPacketHandlerPlugIn : IPacketHandlerPlugIn
{
    /// <inheritdoc />
    public byte Key => StoryWire.Code;

    /// <inheritdoc />
    public bool IsEncryptionExpected => false;

    /// <inheritdoc />
    public ValueTask HandlePacketAsync(Player player, Memory<byte> packet)
    {
        if (!TryValidateRequest(player, packet.Span, out var p, out var hero, out var id, out var lang, out var cmd))
        {
            return ValueTask.CompletedTask;
        }

        var session = StorySession.For(p);
        if (lang is not null)
        {
            session.Language = lang;
            session.NativePanel = true;
        }

        var locale = NarrativeLocale.For(session.Language ?? p.Culture.Name);
        var (verb, args) = StoryDirector.Split(cmd);
        var root = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        if (string.IsNullOrWhiteSpace(root))
        {
            return StoryHost.SendAsync(p, id, locale.Text("host.disabled"));
        }

        if (verb == "classic")
        {
            session.Reset(true);
            return StoryHost.SendAsync(p, id, locale.Text("host.classic"));
        }

        if (verb is "models" or "reload")
        {
            return QueueRoutingReport(p, session, locale, id, verb == "reload");
        }

        if (verb is "online" or "offline")
        {
            return SwitchInferenceMode(p, session, locale, id, verb == "online");
        }

        if (verb is "start" or "new" && !TrySelectTimeline(p, session, hero.Id, args))
        {
            return StoryHost.SendAsync(p, id, locale.Text("host.start"));
        }

        if (!session.Enabled || StoryCapture.World(p, session.Scope, session.Slot, out var founder) is not { } world)
        {
            return StoryHost.SendAsync(p, id, locale.Text("host.start"));
        }

        if (verb == "audience")
        {
            return ToggleAudience(p, session, locale, id, args);
        }

        if (verb == "perform" && !CanPerformStage(p, session, hero.Id, args))
        {
            return StoryHost.SendAsync(p, id, locale.Text("host.stageDenied"));
        }

        if (session.TryBegin(id, verb is "start" or "new") is not { } request)
        {
            return StoryHost.SendAsync(p, id, locale.Text("host.slow"));
        }

        return QueueTurn(p, session, root, world, founder, id, cmd, request, false);
    }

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
        var view = StoryCapture.Snapshot(p, s, founder);
        if (command.StartsWith("talk ", StringComparison.OrdinalIgnoreCase)
            && s.Online
            && view.Speakers.Any(x => x.Companion))
        {
            view = view with { PermitInterjection = s.MayInterject() };
        }

        var context = new QueuedTurnContext(
            p, s, root, world, id, command, view, s.Scope, s.Slot, s.Online, p.CurrentMap, s.NativePanel, job, cue);
        if (!StoryHost.TryQueue(() => ExecuteQueuedTurnAsync(context)))
        {
            s.Finish(job);
            return cue ? ValueTask.CompletedTask : StoryHost.SendAsync(p, id, view.Locale.Text("host.busy"));
        }

        return ValueTask.CompletedTask;
    }

    private static bool TryValidateRequest(
        Player player,
        ReadOnlySpan<byte> span,
        out RemotePlayer remote,
        out MUnique.OpenMU.DataModel.Entities.Character hero,
        out uint id,
        out string? language,
        out string command)
    {
        remote = null!;
        hero = null!;
        id = 0;
        language = null;
        command = string.Empty;
        if (player is not RemotePlayer p
            || p.SelectedCharacter is not { } character
            || p.CurrentMap is null
            || p.Account is null)
        {
            return false;
        }

        var state = p.PlayerState.CurrentState;
        if (state != PlayerState.EnteredWorld && state != PlayerState.NpcDialogOpened)
        {
            return false;
        }

        if (!StoryWire.TryRequest(span, out id, out var payload)
            || !StoryWire.SplitLocale(payload, out language, out command))
        {
            return false;
        }

        remote = p;
        hero = character;
        return true;
    }

    private static ValueTask QueueRoutingReport(
        RemotePlayer player,
        StorySession session,
        NarrativeLocale locale,
        uint id,
        bool reload)
    {
        if (reload && !StoryCapture.MayReload(player))
        {
            return StoryHost.SendAsync(player, id, locale.Text("ui.reloadDenied"));
        }

        var online = session.Online;
        if (session.TryBegin(id, false) is not { } job)
        {
            return StoryHost.SendAsync(player, id, locale.Text("host.slow"));
        }

        if (StoryHost.TryQueue(async () =>
        {
            try
            {
                if (job.IsCancellationRequested)
                {
                    return;
                }

                if (reload && !await player.RunPersistenceExclusiveAsync(
                    () => ValueTask.FromResult(StoryCapture.MayReload(player)),
                    job.Token).ConfigureAwait(false))
                {
                    return;
                }

                var report = StoryHost.Routing(locale, online, reload);
                await StoryHost.SendAsync(player, id, report, job.Token).ConfigureAwait(false);
            }
            catch (Exception) when (job.IsCancellationRequested)
            {
                // Request superseded or player left map/session.
            }
            finally
            {
                session.Finish(job);
            }
        }))
        {
            return ValueTask.CompletedTask;
        }

        session.Finish(job);
        return StoryHost.SendAsync(player, id, locale.Text("host.busy"));
    }

    private static ValueTask SwitchInferenceMode(
        RemotePlayer player,
        StorySession session,
        NarrativeLocale locale,
        uint id,
        bool online)
    {
        if (!session.Enabled)
        {
            return StoryHost.SendAsync(player, id, locale.Text("host.start"));
        }

        session.Reset(false);
        session.Online = online;
        return StoryHost.SendAsync(player, id, locale.Text(session.Online ? "host.online" : "host.offline"));
    }

    private static bool TrySelectTimeline(RemotePlayer player, StorySession session, Guid heroId, string args)
    {
        var parts = args.Split(' ', StringSplitOptions.RemoveEmptyEntries);
        var scope = parts.Length == 0 ? "family" : parts[0];
        var slot = 0;
        if (parts.Length > 2
            || (parts.Length == 2
                && (!int.TryParse(parts[1], NumberStyles.None, CultureInfo.InvariantCulture, out slot) || slot > 7))
            || StoryCapture.World(player, scope, slot, out _) is null)
        {
            return false;
        }

        session.Select(heroId, scope, slot);
        return true;
    }

    private static ValueTask ToggleAudience(
        RemotePlayer player,
        StorySession session,
        NarrativeLocale locale,
        uint id,
        string args)
    {
        if (args is not ("on" or "off") || session.Scope == "family")
        {
            return StoryHost.SendAsync(player, id, locale.Text("host.audienceScope"));
        }

        session.SetAudience(args == "on");
        return StoryHost.SendAsync(player, id, locale.Text(args == "on" ? "host.audienceOn" : "host.audienceOff"));
    }

    private static bool CanPerformStage(RemotePlayer player, StorySession session, Guid heroId, string args) =>
        args is "nearby" or "party"
        && player.Party?.PartyMaster == player
        && !(player.Account!.ChatBanUntil > DateTime.UtcNow)
        && session.TryStage(heroId, false);

    private static async Task ExecuteQueuedTurnAsync(QueuedTurnContext ctx)
    {
        ValueTask<bool> Authorized() => ctx.Player.RunPersistenceExclusiveAsync(
            () => ValueTask.FromResult(IsStillAuthorized(ctx)),
            ctx.Job.Token);

        try
        {
            var result = await StoryHost.RunAsync(
                ctx.Root, ctx.World, ctx.View, ctx.Command, ctx.Online, Authorized, ctx.Job.Token)
                .ConfigureAwait(false);
            if (!await Authorized().ConfigureAwait(false))
            {
                return;
            }

            await DeliverTurnRewardsAndReplyAsync(ctx, result, Authorized).ConfigureAwait(false);
        }
        catch (Exception) when (ctx.Job.IsCancellationRequested)
        {
            // Normalized session cancellation during map change, disconnect, or newer request.
        }
        catch (Exception ex)
        {
            ctx.Player.Logger.LogWarning("Narrative request failed ({ErrorType}).", ex.GetType().Name);
            await TrySendFailureNoticeAsync(ctx).ConfigureAwait(false);
        }
        finally
        {
            ctx.Session.Finish(ctx.Job);
        }
    }

    private static bool IsStillAuthorized(QueuedTurnContext ctx) =>
        !ctx.Job.IsCancellationRequested
        && ctx.Player.Connection is { Connected: true }
        && ctx.Player.SelectedCharacter?.Id == ctx.View.Character
        && ctx.Player.CurrentMap == ctx.Map
        && ctx.Session.Enabled
        && ctx.Session.Scope == ctx.Scope
        && ctx.Session.Slot == ctx.Slot
        && StoryCapture.World(ctx.Player, ctx.Scope, ctx.Slot, out var mustDirect) == ctx.World
        && mustDirect == ctx.View.CanDirect;

    private static async Task DeliverTurnRewardsAndReplyAsync(
        QueuedTurnContext ctx,
        StoryHost.Result result,
        Func<ValueTask<bool>> authorized)
    {
        var reply = result.Performance;
        if (result.AwardedSeals > 0)
        {
            await AwardSealRewardsAsync(ctx.Player, result.AwardedSeals, ctx.Job.Token).ConfigureAwait(false);
        }

        if (reply.PublicPerformance)
        {
            var channel = StoryDirector.Split(ctx.Command).Args;
            await StoryStage.DeliverAsync(ctx.Player, ctx.View, ctx.World, channel, reply.Text, ctx.Job.Token)
                .ConfigureAwait(false);
        }
        else if (reply.Act is "escort" or "hold")
        {
            await ctx.Player.RunPersistenceExclusiveAsync(
                () =>
                {
                    StoryHost.SignalCompanion(ctx.Player, ctx.View, reply.Act);
                    return ValueTask.CompletedTask;
                },
                ctx.Job.Token).ConfigureAwait(false);
        }

        var panel = ctx.NativePanel ? reply.Panel : null;
        await StoryHost.SendAsync(ctx.Player, ctx.Id, reply.Text, ctx.Job.Token, ctx.Cue, panel)
            .ConfigureAwait(false);
        if (result.Background is { } work && ctx.Session.Online)
        {
            await StoryHost.ReflectAsync(work, authorized, ctx.Job.Token).ConfigureAwait(false);
        }
    }

    private static ValueTask AwardSealRewardsAsync(RemotePlayer player, int awardedSeals, CancellationToken ct) =>
        player.RunPersistenceExclusiveAsync(
            async () =>
            {
                var level = Math.Clamp((int)(player.Attributes?[Stats.Level] ?? 1f), 1, 400);
                var zen = (int)Math.Clamp(level * 250L, 500L, 50_000L) * awardedSeals;
                if (player.Inventory?.TryAddMoney(zen) == true)
                {
                    await player.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(v => v.UpdateMoneyAsync())
                        .ConfigureAwait(false);
                }

                if (player.Attributes is not null)
                {
                    var exp = (int)Math.Clamp(level * 120L, 200L, 25_000L) * awardedSeals;
                    await player.AddExperienceAsync(exp, null).ConfigureAwait(false);
                }
            },
            ct);

    private static async Task TrySendFailureNoticeAsync(QueuedTurnContext ctx)
    {
        if (ctx.Cue || ctx.Job.IsCancellationRequested)
        {
            return;
        }

        try
        {
            await StoryHost.SendAsync(ctx.Player, ctx.Id, ctx.View.Locale.Text("host.error"), CancellationToken.None)
                .ConfigureAwait(false);
        }
        catch (Exception)
        {
            // Ignore secondary socket write errors when reporting failure to a disconnecting client.
        }
    }

    private sealed record QueuedTurnContext(
        RemotePlayer Player,
        StorySession Session,
        string Root,
        string World,
        uint Id,
        string Command,
        StoryView View,
        string Scope,
        int Slot,
        bool Online,
        GameMap? Map,
        bool NativePanel,
        CancellationTokenSource Job,
        bool Cue);
}
