// <copyright file="StoryHost.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 协调故事指令、模型输出与版本验证。
// RunAsync、ReflectAsync、Routing
// 连接 ChronicleStore、StoryDirector 与 ModelCluster。
// 写回要校验权限及版本，不能改动失效分支。

namespace MUnique.OpenMU.GameServer.Narrative;

using System.Net.Http;
using System.Threading;
using System.Threading.Channels;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameServer.RemoteView;

/// <summary>
/// Bounded mailbox: preparation commits before external inference; no live map objects enter narrative storage.
/// </summary>
internal static class StoryHost
{
    private static readonly Channel<Func<Task>> Queue = Channel.CreateBounded<Func<Task>>(64);
    private static readonly HttpClient Client = new(new HttpClientHandler { AllowAutoRedirect = false })
    {
        Timeout = Timeout.InfiniteTimeSpan,
    };
    private static readonly ModelRegistry Registry = new(Client);
    private static readonly SemaphoreSlim ReflectionSlots = new(2);

    static StoryHost()
    {
        using (ExecutionContext.SuppressFlow())
        {
            for (int i = 0; i < 8; i++)
            {
                _ = Task.Run(ConsumeAsync);
            }
        }
    }

    internal static bool TryQueue(Func<Task> work) => Queue.Writer.TryWrite(work);

    internal static string Routing(NarrativeLocale l, bool online, bool reload)
    {
        var ok = Registry.Check(Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_MODELS"), reload);
        var published = Registry.Current;
        var rows = new List<string> { l.Text("ui.mode", l.Text(online ? "ui.onlineMode" : "ui.fallbackMode")) };
        if (reload || !ok)
        {
            rows.Add(l.Text(ok ? "ui.reloadOk" : "ui.reloadFail"));
        }

        if (published.Routes.Length == 0)
        {
            rows.Add(l.Text("ui.none"));
        }

        foreach (var r in published.Routes)
        {
            var m = published.Cluster.RouteUsage(r.Name)!;
            var roles = string.Join(" / ", r.Roles.Take(6).Select(k => TranslateRole(l, k)));
            rows.Add(l.Text(
                "ui.meter",
                r.Name,
                roles,
                m.Requests,
                m.InputTokens,
                m.CachedTokens,
                m.RepeatedPrefixes,
                m.Fallbacks));
        }

        rows.Add(l.Text("ui.fallbacks", published.Cluster.LocalReplies));
        return string.Join("\n\n", rows);
    }

    internal static async Task<Result> RunAsync(
        string root,
        string key,
        StoryView v,
        string command,
        bool online,
        Func<ValueTask<bool>> authorized,
        CancellationToken ct)
    {
        var store = new ChronicleStore(root);
        var (verb, args) = StoryDirector.Split(command);
        if (online)
        {
            Registry.Check(Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_MODELS"));
        }

        var models = Registry.Current.Cluster;
        var bot = v.Speakers.FirstOrDefault(s => s.Companion);
        if (v.PermitInterjection && (!online || bot is null || !models.HasDedicatedCompanion(bot.Key)))
        {
            v = v with { PermitInterjection = false };
        }

        var prepared = await PrepareTurnAsync(store, key, v, command, verb, authorized, ct).ConfigureAwait(false);
        var turn = prepared.Turn;
        if (!turn.Generate || prepared.World is not { } snapshot)
        {
            return new Result(new(turn.Text, Panel: turn.Panel), AwardedSeals: prepared.AwardedSeals);
        }

        var loweredArgs = args.ToLowerInvariant();
        var localAct = turn.Role == "companion" && !turn.PublicScene && loweredArgs is "escort" or "hold"
            ? loweredArgs
            : "say";
        var reply = await RenderTurnAsync(
            models, snapshot, v, turn, args, localAct, online, ct).ConfigureAwait(false);
        if (verb == "perform")
        {
            reply = reply with { Act = "say", PublicPerformance = true };
        }

        if (!online && verb is not ("talk" or "companion"))
        {
            return new Result(reply, AwardedSeals: prepared.AwardedSeals);
        }

        var verified = await CommitOutcomeAsync(
            store, key, v, verb, localAct, prepared, snapshot, reply, authorized, ct).ConfigureAwait(false);
        var reflection = online && verified.Digest is { } target
            ? new Reflection(store, key, snapshot.Edition, snapshot, v, models, target)
            : null;
        return new Result(verified.Reply, reflection, prepared.AwardedSeals);
    }

    internal static async Task ReflectAsync(Reflection job, Func<ValueTask<bool>> authorized, CancellationToken ct)
    {
        if (!await ReflectionSlots.WaitAsync(0, ct).ConfigureAwait(false))
        {
            return;
        }

        try
        {
            if (!await authorized().ConfigureAwait(false))
            {
                return;
            }

            var impression = await job.Models.ReflectAsync(
                job.View, job.Viewer, job.Target, ct).ConfigureAwait(false);
            if (impression is null)
            {
                return;
            }

            await job.Store.UpdateAsync(
                job.Key,
                async current =>
                {
                    var updated = current?.Edition == job.Edition
                        && await authorized().ConfigureAwait(false)
                        && current.Witnesses.Refine(job.Target, impression, job.Viewer.Locale);
                    return new ChronicleStore.Change<bool>(updated, updated ? current : null);
                },
                ct).ConfigureAwait(false);
        }
        finally
        {
            ReflectionSlots.Release();
        }
    }

    internal static void SignalCompanion(RemotePlayer p, StoryView view, string act)
    {
        var key = view.Speakers.FirstOrDefault(s => s.Companion)?.Key;
        if (key is null || p.Party?.PartyMaster != p || p.Party is not { } party)
        {
            return;
        }

        foreach (var bot in party.PartyList.OfType<BotPlayer>())
        {
            if (bot.SelectedCharacter is { } ch && "bot:" + ch.Id.ToString("N") == key)
            {
                bot.TryQueueNarrativeSignal(p, act == "escort");
                return;
            }
        }
    }

    internal static async ValueTask SendAsync(
        RemotePlayer p,
        uint id,
        string text,
        CancellationToken ct = default,
        bool cue = false,
        ChroniclePanel? panel = null)
    {
        if (p.Connection is not { Connected: true } connection)
        {
            return;
        }

        var frames = StoryWire.Pages(id, text, cue);
        if (panel is not null && !cue)
        {
            frames = frames.Prepend(StoryWire.PanelFrame(id, panel));
        }

        foreach (var frame in frames)
        {
            ct.ThrowIfCancellationRequested();
            await MUnique.OpenMU.Network.ConnectionExtensions.SendAsync(
                connection,
                () =>
                {
                    frame.AsSpan().CopyTo(connection.Output.GetSpan(frame.Length));
                    return frame.Length;
                }).ConfigureAwait(false);
        }
    }

    private static string TranslateRole(NarrativeLocale locale, string role) =>
        role is "genesis" or "director" or "actor" or "companion" or "reflection" or "scene" or "*"
            ? locale.Text("role." + role)
            : role;

    private static Task<Prepared> PrepareTurnAsync(
        ChronicleStore store,
        string key,
        StoryView view,
        string command,
        string verb,
        Func<ValueTask<bool>> authorized,
        CancellationToken ct)
    {
        var locale = view.Locale;
        return store.UpdateAsync(
            key,
            async current =>
            {
                if (!await authorized().ConfigureAwait(false))
                {
                    return Notice(locale.Text("host.expired"));
                }

                if (current is null && !view.CanDirect)
                {
                    return Notice(locale.Text("host.unfounded"));
                }

                if (current is not null && verb == "new")
                {
                    return Notice(locale.Text("host.slotExists"));
                }

                var world = current ?? new WorldChronicle();
                var beforeSeals = world.Heroes.TryGetValue(view.Character, out var preArc) ? preArc.Seals : 0;
                var turn = StoryDirector.Step(world, view, verb == "new" ? "start" : command);
                var copy = new WorldChronicle
                {
                    Edition = world.Edition,
                    Genre = world.Genre,
                    GenreName = world.GenreName,
                    Lore = world.Lore,
                    Blueprint = world.Blueprint,
                };
                var offer = world.Heroes.TryGetValue(view.Character, out var arc) ? arc.OfferKey : Guid.Empty;
                var awarded = Math.Max(0, (arc?.Seals ?? 0) - beforeSeals);
                return new ChronicleStore.Change<Prepared>(new(copy, turn, offer, awarded), world);
            },
            ct);
    }

    private static Task<Checked> CommitOutcomeAsync(
        ChronicleStore store,
        string key,
        StoryView view,
        string verb,
        string localAct,
        Prepared prepared,
        WorldChronicle snapshot,
        ModelCluster.Performance reply,
        Func<ValueTask<bool>> authorized,
        CancellationToken ct)
    {
        var locale = view.Locale;
        var turn = prepared.Turn;
        return store.UpdateAsync(
            key,
            async current =>
            {
                if (current?.Edition != snapshot.Edition || !await authorized().ConfigureAwait(false))
                {
                    return new ChronicleStore.Change<Checked>(new(new(locale.Text("host.changed")), null));
                }

                var updatedReply = reply;
                var dirty = ApplyBlueprintAndProposal(current, view, turn, verb, prepared.Offer, ref updatedReply);
                var digest = RecordPrivateReplyLetter(current, view, turn, verb, localAct, updatedReply, ref dirty);
                return new ChronicleStore.Change<Checked>(new(updatedReply, digest), dirty ? current : null);
            },
            ct);
    }

    private static bool ApplyBlueprintAndProposal(
        WorldChronicle current,
        StoryView view,
        StoryTurn turn,
        string verb,
        Guid expectedOffer,
        ref ModelCluster.Performance reply)
    {
        var dirty = false;
        if (reply.Blueprint is { } patch && turn.MakeBlueprint && view.CanDirect)
        {
            current.Blueprint = current.EnsureBlueprint() with { Generated = patch };
            current.Witnesses.PublishSeeds(view, patch, current.Edition, current.Genre.CourierMinutes);
            reply = reply with { Panel = StoryDirector.Panel(current, view, current.Heroes[view.Character]) };
            dirty = true;
        }

        if (verb == "commission"
            && current.Heroes.TryGetValue(view.Character, out var arc)
            && arc.Assignment is null
            && arc.OfferKey == expectedOffer
            && reply.Proposal is { } option
            && QuestBoard.CanOffer(option, arc, view))
        {
            arc.Offer = option;
            var changeLine = view.Locale.Text("quest.change", QuestBoard.Describe(option, view.Locale));
            reply = reply with { Text = reply.Text + "\n\n" + changeLine };
            dirty = true;
        }

        return dirty;
    }

    private static WitnessNetwork.DigestTarget? RecordPrivateReplyLetter(
        WorldChronicle current,
        StoryView view,
        StoryTurn turn,
        string verb,
        string localAct,
        ModelCluster.Performance reply,
        ref bool dirty)
    {
        var digest = turn.Digest;
        if (verb is "talk" or "companion"
            && (verb == "talk" || localAct == "say")
            && view.Speakers.FirstOrDefault(s => s.Key == turn.Speaker) is { } npc)
        {
            var personal = reply.PrivateLine ?? turn.Text.Split('\n')[0];
            var after = current.Witnesses.WriteLetter(view, npc, personal, true);
            digest ??= after;
            dirty = true;
        }

        return digest;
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
            var input = turn.PublicScene ? string.Empty : arguments;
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

        return new(text, localAct, Panel: turn.Panel);
    }

    private static ChronicleStore.Change<Prepared> Notice(string text) =>
        new(new(null, new("notice", "ledger", text, []), Guid.Empty, 0));

    private static async Task ConsumeAsync()
    {
        await foreach (var work in Queue.Reader.ReadAllAsync().ConfigureAwait(false))
        {
            try
            {
                await work().ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                System.Diagnostics.Trace.TraceWarning("Narrative delivery failed: {0}", ex.GetType().Name);
            }
        }
    }

    internal sealed record Result(
        ModelCluster.Performance Performance,
        Reflection? Background = null,
        int AwardedSeals = 0);

    internal sealed record Reflection(
        ChronicleStore Store,
        string Key,
        int Edition,
        WorldChronicle View,
        StoryView Viewer,
        ModelCluster Models,
        WitnessNetwork.DigestTarget Target);

    private sealed record Prepared(WorldChronicle? World, StoryTurn Turn, Guid Offer, int AwardedSeals);

    private sealed record Checked(ModelCluster.Performance Reply, WitnessNetwork.DigestTarget? Digest);
}
