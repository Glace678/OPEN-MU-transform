// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 协调故事指令、模型输出与版本验证。
// RunAsync、ReflectAsync
// 连接 ChronicleStore、StoryDirector 与 ModelCluster。
// 写回要校验权限及版本，不能改动失效分支。

namespace MUnique.OpenMU.GameServer.Narrative;

using System.IO;
using System.Net.Http;
using System.Threading;
using System.Threading.Channels;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameServer.RemoteView;

/// <summary>Bounded mailbox: preparation commits before external inference; no live map objects enter narrative storage.</summary>
internal static class StoryHost
{
    private const int ReflectionQueueCapacity = 32;
    private const int ReflectionWorkerCount = 2;
    private static readonly Channel<Func<Task>> Queue = Channel.CreateBounded<Func<Task>>(64);
    private static readonly Channel<ReflectionWork> ReflectionQueue =
        Channel.CreateBounded<ReflectionWork>(ReflectionQueueCapacity);
    private static readonly HttpClient Client = new(new HttpClientHandler { AllowAutoRedirect=false });
    private static readonly ModelRegistry Registry = new(Client);
    private static readonly SemaphoreSlim ReflectionSlots = new(ReflectionWorkerCount);

    static StoryHost()
    {
        using (ExecutionContext.SuppressFlow())
        {
            for (int i = 0; i < 8; i++) _ = Task.Run(ConsumeAsync);
            for (int i = 0; i < ReflectionWorkerCount; i++) _ = Task.Run(ConsumeReflectionAsync);
        }
    }

    internal static bool TryQueue(Func<Task> work) => Queue.Writer.TryWrite(work);

    internal static bool TryQueueReflection(
        Reflection job,
        Func<ValueTask<bool>> authorized,
        CancellationToken cancellationToken,
        ILogger? logger = null)
    {
        if (cancellationToken.IsCancellationRequested)
        {
            return false;
        }

        return ReflectionQueue.Writer.TryWrite(new(job, authorized, cancellationToken, logger));
    }

    internal static string Routing(NarrativeLocale l,bool online,bool reload)
    {
        var ok = Registry.Check(Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_MODELS"),reload);
        var published=Registry.Current;
        var rows=new List<string> { l.Text("ui.mode",l.Text(online ? "ui.onlineMode" : "ui.fallbackMode")) };
        if (reload || !ok) rows.Add(l.Text(ok ? "ui.reloadOk" : "ui.reloadFail"));
        if (published.Routes.Length==0) rows.Add(l.Text("ui.none"));
        foreach (var r in published.Routes)
        {
            var m=published.Cluster.RouteUsage(r.Name)!;
            var roles=string.Join(" / ",r.Roles.Take(6).Select(k
                =>k is "genesis" or "director" or "actor" or "companion" or "reflection" or "scene" or "*"
                ? l.Text("role."+k) : k));
            rows.Add(l.Text("ui.meter",r.Name,roles,m.Requests,m.InputTokens,m.CachedTokens,m.RepeatedPrefixes,
                m.Fallbacks));
        }

        rows.Add(l.Text("ui.fallbacks",published.Cluster.LocalReplies));
        return string.Join("\n\n",rows);
    }

    internal sealed record Result(ModelCluster.Performance Performance,Reflection? Background = null,int AwardedSeals =
        0);
    internal sealed record Reflection(ChronicleStore Store,string Key,int Edition,WorldChronicle View,StoryView Viewer,
        ModelCluster Models,WitnessNetwork.DigestTarget Target);

    internal static async Task<Result> RunAsync(string root,string key,StoryView v,string command,bool online,
        Func<ValueTask<bool>> authorized,CancellationToken ct)
    {
        var store=new ChronicleStore(root); var l=v.Locale; var (verb,args)=StoryDirector.Split(command);
        if (online) Registry.Check(Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_MODELS"));
        var models=Registry.Current.Cluster;
        var bot=v.Speakers.FirstOrDefault(s=>s.Companion);
        if (v.PermitInterjection && (!online || bot==null || !models.HasDedicatedCompanion(bot.Key))) v=
            v with { PermitInterjection=false };
        var prepared=await store.UpdateAsync(key,async current =>
        {
            if (!await authorized().ConfigureAwait(false)) return Notice(l.Text("host.expired"));
            if (current==null && !v.CanDirect) return Notice(l.Text("host.unfounded"));
            if (current!=null && verb=="new") return Notice(l.Text("host.slotExists"));
            var world=current ?? new WorldChronicle();
            var beforeSeals=world.Heroes.TryGetValue(v.Character,out var preArc) ? preArc.Seals : 0;
            var turn=StoryDirector.Step(world,v,verb=="new" ? "start" : command);
            var copy=new WorldChronicle { Edition=world.Edition,Genre=world.Genre,GenreName=world.GenreName,Lore=
                world.Lore,Blueprint=world.Blueprint };
            var offer=world.Heroes.TryGetValue(v.Character,out var arc) ? arc.OfferKey : Guid.Empty;
            var awarded=Math.Max(0,(arc?.Seals ?? 0)-beforeSeals);
            return new ChronicleStore.Change<Prepared>(new(copy,turn,offer,awarded),world);
        },ct).ConfigureAwait(false);
        var t=prepared.Turn;
        if (!t.Generate || prepared.World is not { } snapshot)
            return new(new(t.Text, Panel: t.Panel, PrivateNotice: t.PrivateNotice),
                AwardedSeals: prepared.AwardedSeals);

        var localAct=t.Role=="companion" && !t.PublicScene && args.ToLowerInvariant() is "escort" or "hold"
            ? args.ToLowerInvariant() : "say";
        var reply = await RenderTurnAsync(models, snapshot, v, t, args, localAct, online, ct).ConfigureAwait(false);
        if (verb=="perform") reply=reply with { Act="say",PublicPerformance=true };
        if (!online && verb is not ("talk" or "companion")) return new(reply,AwardedSeals:prepared.AwardedSeals);
        var verify=await store.UpdateAsync(key,async current =>
        {
            if (current?.Edition!=snapshot.Edition || !await authorized().ConfigureAwait(false))
                return new ChronicleStore.Change<Checked>(new(new(l.Text("host.changed")),null));
            bool dirty=false;
            WitnessNetwork.DigestTarget? digest=t.Digest;
            if (reply.Blueprint is { } patch && t.MakeBlueprint && v.CanDirect)
            {
                current.Blueprint=current.EnsureBlueprint() with { Generated=patch };
                current.Witnesses.PublishSeeds(v,patch,current.Edition,current.Genre.CourierMinutes);
                reply=reply with { Panel=StoryDirector.Panel(current,v,current.Heroes[v.Character]) };
                dirty=true;
            }
            if (verb=="commission" && current.Heroes.TryGetValue(v.Character,out var a) && a.Assignment==null &&
                a.OfferKey==prepared.Offer && reply.Proposal is { } option && QuestBoard.CanOffer(option,a,v))
            {
                a.Offer=option;
                reply=reply with { Text=reply.Text+"\n\n"+l.Text("quest.change",QuestBoard.Describe(option,l)) };
                dirty=true;
            }
            if (verb is "talk" or "companion" && (verb=="talk" || localAct=="say") && v.Speakers.FirstOrDefault(s
                =>s.Key==t.Speaker) is { } npc)
            {
                var personal=reply.PrivateLine ?? t.Text.Split('\n')[0];
                var after=current.Witnesses.WriteLetter(v,npc,personal,true);
                digest ??= after;
                dirty=true;
            }
            return new ChronicleStore.Change<Checked>(new(reply,digest),dirty ? current : null);
        },ct).ConfigureAwait(false);
        return new(verify.Reply,online && verify.Digest is { } target ? new(store,key,snapshot.Edition,snapshot,v,
            models,target) : null,prepared.AwardedSeals);

        static ChronicleStore.Change<Prepared> Notice(string text) => new(new(null,new("notice","ledger",text,[]),
            Guid.Empty,0));
    }

    private static async Task<ModelCluster.Performance> RenderTurnAsync(
        ModelCluster models,
        WorldChronicle snapshot,
        StoryView view,
        StoryTurn turn,
        string arguments,
        string localAct,
        bool online,
        CancellationToken cancellationToken)
    {
        if (online)
        {
            var input = turn.PublicScene ? "" : arguments;
            return await models.PerformAsync(snapshot, view, turn, input, cancellationToken).ConfigureAwait(false);
        }

        models.RecordLocal();
        var text = turn.Text;
        if (turn.PublicScene
            && turn.Partner is { } partner
            && view.Speakers.FirstOrDefault(speaker => speaker.Key == partner) is { } other)
        {
            var name = WorldLens.Name(snapshot.EnsureBlueprint(), other, view.Locale);
            var lineKey = other.Stance == "skeptic" ? "npc.secondSkeptic" : "npc.secondGuide";
            text += "\n\n" + name + " · " + view.Locale.Text(lineKey);
        }

        return new(text, localAct, Panel: turn.Panel, PrivateNotice: turn.PrivateNotice);
    }

    internal static async Task ReflectAsync(Reflection job,Func<ValueTask<bool>> authorized,CancellationToken ct)
    {
        await ReflectionSlots.WaitAsync(ct).ConfigureAwait(false);
        try
        {
            if (!await authorized().ConfigureAwait(false)) return;
            var impression=await job.Models.ReflectAsync(job.View,job.Viewer,job.Target,ct).ConfigureAwait(false);
            if (impression==null) return;
            await job.Store.UpdateAsync(job.Key,async current =>
            {
                bool updated=current?.Edition==job.Edition && await authorized().ConfigureAwait(false) &&
                    current.Witnesses.Refine(job.Target,impression,job.Viewer.Locale);
                return new ChronicleStore.Change<bool>(updated,updated ? current : null);
            },ct).ConfigureAwait(false);
        }
        finally { ReflectionSlots.Release(); }
    }

    internal static void SignalCompanion(RemotePlayer p,StoryView view,string act)
    {
        var key=view.Speakers.FirstOrDefault(s=>s.Companion)?.Key;
        if (key==null || p.Party?.PartyMaster!=p || p.Party is not { } party) return;
        foreach (var bot in party.PartyList.OfType<BotPlayer>())
            if (bot.SelectedCharacter is { } ch && "bot:"+ch.Id.ToString("N")==key) { bot.TryQueueNarrativeSignal(p,
                act=="escort"); return; }
    }

    internal static async ValueTask SendAsync(RemotePlayer p,uint id,string text,CancellationToken ct=default,bool cue=
        false,ChroniclePanel? panel=null)
    {
        if (p.Connection is not { Connected:true } connection) return;
        var frames=StoryWire.Pages(id,text,cue);
        if (panel!=null && !cue) frames=frames.Prepend(StoryWire.PanelFrame(id,panel));
        foreach (var frame in frames)
        {
            ct.ThrowIfCancellationRequested();
            await MUnique.OpenMU.Network.ConnectionExtensions.SendAsync(connection,() =>
            {
                frame.AsSpan().CopyTo(connection.Output.GetSpan(frame.Length));
                return frame.Length;
            }).ConfigureAwait(false);
        }
    }

    private static async Task ConsumeAsync()
    {
        await foreach (var work in Queue.Reader.ReadAllAsync().ConfigureAwait(false))
        {
            try { await work().ConfigureAwait(false); }
            catch (Exception ex) { System.Diagnostics.Trace.TraceWarning("Narrative delivery failed: {0}",ex.GetType(
                ).Name); }
        }
    }

    private static async Task ConsumeReflectionAsync()
    {
        await foreach (var work in ReflectionQueue.Reader.ReadAllAsync().ConfigureAwait(false))
        {
            if (work.CancellationToken.IsCancellationRequested) continue;
            try { await ReflectAsync(work.Job, work.Authorized, work.CancellationToken).ConfigureAwait(false); }
            catch (OperationCanceledException) when (work.CancellationToken.IsCancellationRequested) { }
            catch (Exception ex) { LogReflectionFailure(work.Logger, ex); }
        }
    }

    private static void LogReflectionFailure(ILogger? logger, Exception ex)
    {
        if (logger != null)
        {
            Microsoft.Extensions.Logging.LoggerExtensions.LogWarning(
                logger,
                "Narrative reflection failed ({ErrorType}).",
                ex.GetType().Name);
            return;
        }

        System.Diagnostics.Trace.TraceWarning("Narrative reflection failed: {0}", ex.GetType().Name);
    }

    private sealed record ReflectionWork(
        Reflection Job,
        Func<ValueTask<bool>> Authorized,
        CancellationToken CancellationToken,
        ILogger? Logger);
    private sealed record Prepared(WorldChronicle? World,StoryTurn Turn,Guid Offer,int AwardedSeals);
    private sealed record Checked(ModelCluster.Performance Reply,WitnessNetwork.DigestTarget? Digest);
}
