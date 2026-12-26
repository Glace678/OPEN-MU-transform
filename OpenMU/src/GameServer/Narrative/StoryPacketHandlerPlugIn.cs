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
[MinimumClient(6,0,ClientLanguage.Invariant)]
internal sealed class StoryPacketHandlerPlugIn : IPacketHandlerPlugIn
{
    public byte Key => StoryWire.Code;
    public bool IsEncryptionExpected => false;

    public ValueTask HandlePacketAsync(Player player,Memory<byte> packet)
    {
        if (player is not RemotePlayer p || p.SelectedCharacter is not { } hero || p.CurrentMap==null || p.Account==null
            ||
            (p.PlayerState.CurrentState!=PlayerState.EnteredWorld
                && p.PlayerState.CurrentState!=PlayerState.NpcDialogOpened) ||
            !StoryWire.TryRequest(packet.Span,out var id,out var payload) || !StoryWire.SplitLocale(payload,
                out var language,out var command)) return ValueTask.CompletedTask;
        var s=StorySession.For(p);
        if (language!=null) { s.Language=language; s.NativePanel=true; }
        var l=NarrativeLocale.For(s.Language ?? p.Culture.Name);
        var (verb,args)=StoryDirector.Split(command);
        var root=Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        if (string.IsNullOrWhiteSpace(root)) return Say("host.disabled");
        if (verb=="classic") { s.Reset(true); return Say("host.classic"); }
        if (verb is "models" or "reload")
        {
            if (verb=="reload" && !StoryCapture.MayReload(p)) return Say("ui.reloadDenied");
            bool online=s.Online;
            if (s.TryBegin(id,false) is not { } job) return Say("host.slow");
            if (StoryHost.TryQueue(async () =>
            {
                try
                {
                    if (job.IsCancellationRequested || (verb=="reload" && !await p.RunPersistenceExclusiveAsync(
                        () => ValueTask.FromResult(StoryCapture.MayReload(p)),job.Token).ConfigureAwait(false))) return;
                    await StoryHost.SendAsync(p,id,StoryHost.Routing(l,online,verb=="reload"),job.Token).ConfigureAwait(
                        false);
                }
                catch (OperationCanceledException) when (job.IsCancellationRequested) { }
                finally { s.Finish(job); }
            })) return ValueTask.CompletedTask;
            s.Finish(job);
            return Say("host.busy");
        }
        if (verb=="online" || verb=="offline")
        {
            // Scope and mode are distinct. Changing inference mode never creates a world line implicitly.
            if (!s.Enabled) return Say("host.start");
            s.Reset(false);
            s.Online=verb=="online";
            return Say(s.Online ? "host.online" : "host.offline");
        }
        if (verb is "start" or "new")
        {
            var parts=args.Split(' ',StringSplitOptions.RemoveEmptyEntries); var scope=parts.Length==0 ? "family"
                : parts[0]; var slot=0;
            if (parts.Length>2 || (parts.Length==2 && (!int.TryParse(parts[1],NumberStyles.None,
                CultureInfo.InvariantCulture,out slot) || slot>7)) ||
                StoryCapture.World(p,scope,slot,out _)==null) return Say("host.start");
            s.Select(hero.Id,scope,slot);
        }
        if (!s.Enabled || StoryCapture.World(p,s.Scope,s.Slot,out var founder) is not { } world) return Say(
            "host.start");
        if (verb=="audience")
        {
            if (args is not ("on" or "off") || s.Scope=="family") return Say("host.audienceScope");
            s.SetAudience(args=="on"); return Say(args=="on" ? "host.audienceOn" : "host.audienceOff");
        }
        if (verb=="perform" && (args is not ("nearby" or "party") || p.Party?.PartyMaster!=p
            || p.Account.ChatBanUntil>DateTime.UtcNow ||
            !s.TryStage(hero.Id,false))) return Say("host.stageDenied");
        if (s.TryBegin(id,verb is "start" or "new") is not { } request) return Say("host.slow");
        return QueueTurn(p,s,root,world,founder,id,command,request,false);

        ValueTask Say(string key) => StoryHost.SendAsync(p,id,l.Text(key));
    }

    /// <summary>Uses the player-owned money boundary, shared with trading and purchases.</summary>
    /// <param name="player">The player receiving the reward.</param>
    /// <param name="zen">The awarded amount.</param>
    /// <returns>Whether the existing inventory limit accepted the reward.</returns>
    internal static bool TryGrantStoryMoney(Player player, int zen) => player.TryAddMoney(zen);

    internal static ValueTask QueueTurn(RemotePlayer p,StorySession s,string root,string world,bool founder,uint id,
        string command,CancellationTokenSource job,bool cue)
    {
        var view=StoryCapture.Snapshot(p,s,founder);
        var online=s.Online;
        if (command.StartsWith("talk ",StringComparison.OrdinalIgnoreCase) && online && view.Speakers.Any(x
            =>x.Companion))
            view=view with { PermitInterjection=s.MayInterject() };
        var scope=s.Scope; var slot=s.Slot; var map=p.CurrentMap; var panel=s.NativePanel;
        var lifecycle=s.LifecycleToken;
        ValueTask<bool> Authorized(CancellationToken ct) => p.RunPersistenceExclusiveAsync(() => ValueTask.FromResult(
            !ct.IsCancellationRequested &&
            p.Connection is { Connected:true } && p.SelectedCharacter?.Id==view.Character && p.CurrentMap==map
                && s.Enabled && s.Scope==scope && s.Slot==slot &&
            StoryCapture.World(p,scope,slot,out var mustDirect)==world && mustDirect==view.CanDirect),ct);

        if (!StoryHost.TryQueue(async () =>
        {
            try
            {
                var result=await StoryHost.RunAsync(root,world,view,command,online,() => Authorized(job.Token),
                    job.Token).ConfigureAwait(false);
                if (!await Authorized(job.Token).ConfigureAwait(false)) return;
                var reply=result.Performance;
                if (result.AwardedSeals > 0)
                {
                    await p.RunPersistenceExclusiveAsync(async () =>
                    {
                        var level = Math.Clamp((int)(p.Attributes?[MUnique.OpenMU.GameLogic.Attributes.Stats.Level]
                            ?? 1f), 1, 400);
                        var zen = (int)Math.Clamp(level * 250L, 500L, 50_000L) * result.AwardedSeals;
                        if (TryGrantStoryMoney(p, zen))
                            await p.InvokeViewPlugInAsync<MUnique.OpenMU.GameLogic.Views.Inventory.IUpdateMoneyPlugIn>(v
                                => v.UpdateMoneyAsync()).ConfigureAwait(false);
                        if (p.Attributes != null)
                            await p.AddExperienceAsync((int)Math.Clamp(level * 120L, 200L,
                                25_000L) * result.AwardedSeals, null).ConfigureAwait(false);
                    }, job.Token).ConfigureAwait(false);
                }
                if (reply.PublicPerformance)
                    await StoryStage.DeliverAsync(p,view,world,StoryDirector.Split(command).Args,reply.Text,job.Token)
                        .ConfigureAwait(false);
                else if (reply.Act is "escort" or "hold")
                    await p.RunPersistenceExclusiveAsync(() => { StoryHost.SignalCompanion(p,view,
                        reply.Act); return ValueTask.CompletedTask; },job.Token).ConfigureAwait(false);
                var playerText = string.IsNullOrEmpty(reply.PrivateNotice)
                    ? reply.Text
                    : reply.Text + "\n\n" + reply.PrivateNotice;
                await StoryHost.SendAsync(p,id,playerText,job.Token,cue,panel ? reply.Panel : null).ConfigureAwait(
                    false);
                if (result.Background is { } work && online)
                    StoryHost.TryQueueReflection(work,() => Authorized(lifecycle),lifecycle,p.Logger);
            }
            catch (OperationCanceledException) when (job.IsCancellationRequested) { }
            catch (Exception ex)
            {
                Microsoft.Extensions.Logging.LoggerExtensions.LogWarning(p.Logger,
                    "Narrative request failed ({ErrorType}).",ex.GetType().Name);
                if (!cue && !job.IsCancellationRequested) await StoryHost.SendAsync(p,id,view.Locale.Text("host.error"),
                    job.Token).ConfigureAwait(false);
            }
            finally { s.Finish(job); }
        }))
        {
            s.Finish(job);
            return cue ? ValueTask.CompletedTask : StoryHost.SendAsync(p,id,view.Locale.Text("host.busy"));
        }

        return ValueTask.CompletedTask;
    }
}
