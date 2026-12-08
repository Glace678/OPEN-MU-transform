using System.Net;
using System.Text;
using System.Text.Json;
using MUnique.OpenMU.GameLogic.Narrative;
using static NarrativeContract.Program;

namespace NarrativeContract;

internal static class UpgradeChecks
{
    internal static async Task Run()
    {
        var first = new StorySpeaker(WorldBlueprint.KeyFor(251), "铁匠汉斯", "skeptic");
        var second = new StorySpeaker(WorldBlueprint.KeyFor(245), "苏菲", "skeptic");
        var bot = new StorySpeaker("bot:02", "米拉", "keeper", true);
        var v = View("0:0", "house", Guid.NewGuid(), first, bot) with { Language = "zh-CN" };
        var w = new WorldChronicle();
        var original = StoryDirector.Step(w, v, "start");
        Check(original.Panel?.Title.Contains("不见的归途") == true && original.Text.Contains("当前目标") && !original.Text.Contains("Volume"), "Chinese locale on status");
        Check(w.Blueprint!.Regions.Select(x => x.Id).SequenceEqual(new[] { 0, 1, 2, 3, 4, 7, 8, 10, 34, 37, 57 }), "Core atlas anchors are full and stable");
        var theme = StoryDirector.Step(w, v, "theme 深海潮汐吞没苍穹");
        Check(theme.MakeBlueprint && theme.Panel!.Title.Contains("水下钟声") && theme.Panel.World.Contains("珊瑚") && !theme.Panel.World.Contains("Lorencia"), "Theme redefines acts, faction and landmark");
        Check(w.Blueprint.Cast.Single(p => p.Id == 251).Desire.Zh.Contains("假印") &&
            w.Witnesses.Nodes[first.Key].Links[second.Key].Kind == "rival", "Canonical classic NPC personas and pre-seeded rivalry");
        w.Witnesses.Publish(v, "深夜有人重印了铁匠的蜡封", 9, 2);
        var far = v with { MapKey = "2:0", Speakers = [second], Now = v.Now.AddMinutes(5) };
        w.Witnesses.Deliver(far.Now, 2);
        Check(!w.Witnesses.Recall(far, second).Any(x => x.Contains("铁匠的蜡封")), "No rumor before intercity delay");
        far = far with { Now = v.Now.AddMinutes(6) }; w.Witnesses.Deliver(far.Now, 2);
        Check(w.Witnesses.Recall(far, second).Any(x => x.Contains("道听途说") && x.Contains("铁匠的蜡封")), "Preseeded relationship carries evidence without meeting both NPCs");
        var npc = StoryDirector.Step(w, v, "talk 我答应带来旧城第十枚青玉印");
        Check(npc.Text.Contains("铁匠汉斯") && npc.Text.Contains("铸造") && npc.Panel!.Objective.Contains("当前目标"), "Authored offline voice and header");
        WitnessNetwork.DigestTarget? digest = null;
        for (int i = 0; i < 52; i++)
            digest = w.Witnesses.WriteLetter(v with { Now = v.Now.AddMinutes(i + 1) }, first, "这是后来的问候，第 " + i + " 次") ?? digest;
        Check(w.Witnesses.Digests.Values.Single().Count == 6 && w.Witnesses.Recall(v, first).Any(x => x.Contains("旧城第十枚青玉印")), "Early named promise survives more than fifty exchanges and digest merges");
        Check(digest != null && w.Witnesses.Refine(digest, "记得他来过多次，但没有新承诺", v.Locale), "Model impression enriches a valid current digest");
        Check(!w.Witnesses.Recall(v with { Character = Guid.NewGuid() }, first).Any(x => x.Contains("青玉印")) &&
            !w.Witnesses.PublicFor(v, first, true).Any(x => x.Contains("青玉印")), "Old private facts never cross accounts or public staging");
        var epoch = Guid.NewGuid();
        var loss = v with { Combat = new(0, Epoch: epoch, Marks: [new(1, 25, v.MapKey, CombatMarkKind.Defeat, true)]) };
        StoryDirector.Step(w, loss, "commission");
        Check(w.Heroes[v.Character].Nemeses[25].Rebuffs == 1 && w.Heroes[v.Character].Offer == "revenge", "Death creates a named revenge commission from a verified boss");
        StoryDirector.Step(w, loss, "accept");
        Check(w.Heroes[v.Character].Assignment?.Target == 25 && w.Heroes[v.Character].Nemeses[25].Rebuffs == 1, "No repeated event credit on re-read");
        var victory = loss with { Combat = new(1, Epoch: epoch, Marks: [new(2, 25, v.MapKey, CombatMarkKind.Victory, true)]) };
        var avenged = StoryDirector.Step(w, victory, "status");
        Check(w.Heroes[v.Character].Nemeses[25].Avenged && w.Heroes[v.Character].Seals == 1 && avenged.Text.Contains("血债已偿"),
            "Exact boss victory resolves the matching commission and localized ledger");
        Check(ThreatRegistry.IsStrong(18, 10, 10, TimeSpan.Zero) && !ThreatRegistry.IsStrong(12, 10, 10, TimeSpan.Zero) && ThreatRegistry.IsStrong(812, 10, 10, TimeSpan.Zero, "Skeleton King") && ThreatRegistry.IsStrong(77, 10, 10, TimeSpan.Zero) &&
            ThreatRegistry.IsStrong(812, 110, 8000, TimeSpan.FromMinutes(5)) && !ThreatRegistry.IsStrong(900, 20, 50, TimeSpan.Zero),
            "Early boss, later boss and custom elite classification");
        Check(NarrativeLocale.For("zh-Hant").Text("host.classic").Contains("經典模式"), "Traditional locale selection");
        var longP = PromptBook.Build(w, v, npc, "近期谈话不可置顶", 8192)!;
        var same = PromptBook.Build(w, far with { Language = "en", Character = Guid.NewGuid(), Now = far.Now.AddDays(1) }, npc with { Speaker = second.Key, Role = "scene" }, "other player", 8192)!;
        Check(Encoding.UTF8.GetByteCount(longP.Prefix) >= 4200 && longP.Prefix == same.Prefix && longP.Hash == same.Hash && longP.Suffix != same.Suffix,
            "Cross-language, cross-NPC, cross-region, cross-player exact long-prefix identity");
        var compact = PromptBook.Build(w, v, npc, "短窗口", 4096)!;
        Check(compact.Tier == "compact" && Encoding.UTF8.GetByteCount(compact.Prefix + compact.Suffix) <= 4096 - 830 && compact.Prefix.Length < longP.Prefix.Length, "Adaptive 4K budget");
        Check(PromptBook.Build(w, v, theme, w.Lore, 8192) is { MaxOutput: 1050 }, "8K route still fits real genesis output reserve");
        Check(PromptBook.Build(w, v, theme, w.Lore, 16384, "static", 4096) is { Tier: "static", MaxOutput: 1050 }, "16K static route fits Chinese genesis output reserve");
        var patch = MakePatch("铜誓守藏会");
        var validated = BlueprintPatch.Parse(patch, w.Blueprint, v.Locale);
        Check(validated?.Acts.Length == 4 && validated.Rumors.Length == 2 && BlueprintPatch.Parse(patch.Replace("\"id\":0", "\"id\":666"), w.Blueprint, v.Locale) == null &&
            BlueprintPatch.Parse(patch.Replace("\"index\":1", "\"index\":0"), w.Blueprint, v.Locale) == null, "Strict patch rejects unknown maps and duplicate acts");
        await Routing(w, v, npc, theme, bot, patch);
        await ParallelUpdate();
    }

    private static string MakePatch(string faction) => JsonSerializer.Serialize(new
    {
        faction,
        acts = Enumerable.Range(0, 4).Select(i => new { index = i, title = "潮中残碑" + i, conflict = "两岸守望者争夺一册航路簿。" }),
        regions = new[] { new { id = 0, landmark = "铜色水钟", faction, crisis = "深潮越过旧路。" } },
        rumors = new[] { new { region = 0, line = "第一声钟在水底响起。" }, new { region = 2, line = "雪堂收到未署名的潮汐图。" } },
    });

    private static async Task Routing(WorldChronicle w, StoryView v, StoryTurn npc, StoryTurn genesis, StorySpeaker bot, string patch)
    {
        var requests = new List<(string Route, string Body)>();
        using var client = new HttpClient(new Fake(async (req, ct) =>
        {
            var path = req.RequestUri!.AbsolutePath;
            requests.Add((path, await req.Content!.ReadAsStringAsync(ct)));
            const string line = "{\"act\":\"say\",\"line\":\"潮声只回答了两次。\",\"facts\":[]}";
            var result = path == "/genesis" ? patch : path == "/wrong" ? line.Replace("潮声只回答了两次。", "This line breaks immersion.") : line;
            return new HttpResponseMessage(HttpStatusCode.OK)
            {
                Content = new StringContent(JsonSerializer.Serialize(new
                {
                    choices = new[] { new { message = new { content = result } } },
                    usage = new { prompt_tokens = 1500, prompt_tokens_details = new { cached_tokens = 1152 } },
                }), Encoding.UTF8, "application/json"),
            };
        }));
        ModelRoute Route(string name, string role) => new(name, "openai", "https://chronicle.test/" + name, "fixture", [role], 8192, 3000);
        var c = new ModelCluster([Route("genesis", "genesis"), Route("wrong", "actor"), Route("actor", "actor"),
            Route("friend", "companion"), Route("reflect", "reflection"), Route("director", "director")], client);
        var generated = await c.PerformAsync(w, v, genesis, "深海", default);
        Check(generated.Blueprint?.Regions.Single().Landmark == "铜色水钟", "Mock production genesis transport decodes patch, not speech");
        var live = StoryDirector.Step(w, v with { PermitInterjection = true }, "talk 青玉私函不可转发");
        Check(live.Partner == bot.Key, "Nearby dedicated companion gets a private-scene beat");
        var answer = await c.PerformAsync(w, v, live, "青玉私函不可转发", default);
        Check(answer.Text.Contains("米拉") && answer.Text.Contains("潮声") && !answer.Text.Contains("This line") &&
            !requests.Last(x => x.Route == "/friend").Body.Contains("青玉私函不可转发") &&
            !requests.Last(x => x.Route == "/friend").Body.Contains("旧城第十枚青玉印"), "Wrong language falls back; automatic other provider never receives private input or earlier letters");
        var director = StoryDirector.Step(w, v, "inspect");
        answer = await c.PerformAsync(w, v, director, "", default);
        Check(answer.Text.Contains("潮声") && answer.Text.Contains("拓下") && !answer.Text.Any(c => char.IsAsciiLetter(c)),
            "Localized chapter bridge never appends English state");
        await c.PerformAsync(w, v, director, "", default);
        var meter = c.RouteUsage("director");
        Check(meter is { Requests: 2, InputTokens: 3000, CachedTokens: 2304, RepeatedPrefixes: 1 }, "Usage separates provider cached tokens from repeated hash: " + meter);
        var tmp = Path.GetTempFileName();
        try
        {
            await File.WriteAllTextAsync(tmp, JsonSerializer.Serialize(new[] { Route("first", "actor") }));
            var reg = new ModelRegistry(client);
            Check(reg.Check(tmp, true) && reg.Current.Routes.Single().Name == "first", "Valid route generation loaded");
            var previous = reg.Current;
            await File.WriteAllTextAsync(tmp, "{malformed");
            Check(!reg.Check(tmp, true) && ReferenceEquals(reg.Current, previous), "Invalid hot reload preserves last known-good routes");
            await File.WriteAllTextAsync(tmp, JsonSerializer.Serialize(new[] { Route("friend", "companion") }));
            Check(reg.Check(tmp, true) && reg.Current.Generation == previous.Generation + 1 && !previous.Cluster.HasDedicatedCompanion(bot.Key) &&
                reg.Current.Cluster.HasDedicatedCompanion(bot.Key), "Atomic reload shares old immutable generation with in-flight turns");
        }
        finally { File.Delete(tmp); }
    }

    private static async Task ParallelUpdate()
    {
        var temp = Path.Combine(Path.GetTempPath(), "chronicle-realm-" + Guid.NewGuid().ToString("N"));
        try
        {
            var store = new ChronicleStore(temp);
            using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(30));
            var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var heroes = Enumerable.Range(0, 30).Select(_ => Guid.NewGuid()).ToArray();
            var jobs = heroes.Select(async hero =>
            {
                await start.Task;
                return await new ChronicleStore(Path.Combine(temp, ".")).UpdateAsync("single/realm", old =>
                {
                    var w = old ?? new();
                    StoryDirector.Step(w, View(hero: hero), "inspect");
                    return ValueTask.FromResult(new ChronicleStore.Change<bool>(true, w));
                }, stop.Token);
            }).ToArray();
            start.SetResult();
            Check((await Task.WhenAll(jobs)).All(x => x), "No rejected same-process writer");
            var saved = await store.ReadAsync("single/realm", stop.Token);
            Check(saved?.Revision == 30 && saved.Heroes.Count == 30 && heroes.All(h => saved.Heroes[h].Evidence == 1),
                "Each realm update serialized exactly once with correct revision");
            Check(!Directory.EnumerateFiles(temp, "*.tmp").Any() && Directory.GetFiles(temp, "*.json").Length == 1,
                "No interrupted temporary files leaked and single *.json invariant holds");

            saved!.Lore = "uncommitted-mutated-reference";
            var freshRead = await store.ReadAsync("single/realm", stop.Token);
            Check(freshRead!.Lore != "uncommitted-mutated-reference", "Fresh deserialization isolates uncommitted caller mutations");

            var primaryPath = Directory.GetFiles(temp, "*.json").Single();
            var lockPath = primaryPath + ".lock";
            var leasePath = primaryPath + ".lease";
            var expiredLease = new ChronicleIntegrity.LeaseMetadata(999999, 1000, 2000, "crashed-holder");
            File.WriteAllBytes(lockPath, JsonSerializer.SerializeToUtf8Bytes(expiredLease));
            File.WriteAllBytes(leasePath, JsonSerializer.SerializeToUtf8Bytes(expiredLease));
            File.SetAttributes(lockPath, FileAttributes.ReadOnly);
            var recoveryStore = new ChronicleStore(temp, new ChronicleStore.Options(
                StaleLockTimeout: TimeSpan.FromMilliseconds(200),
                LockAcquireTimeout: TimeSpan.FromSeconds(2)));
            await recoveryStore.UpdateAsync("single/realm", current =>
                ValueTask.FromResult(new ChronicleStore.Change<bool>(true, current)), stop.Token);
            Check(recoveryStore.StaleLocksRecovered == 1 && (await store.ReadAsync("single/realm", stop.Token))!.Revision == 31,
                "Expired read-only stale lock lease is safely broken and revision advances");
        }
        finally
        {
            if (Directory.Exists(temp))
            {
                foreach (var file in Directory.EnumerateFiles(temp, "*", SearchOption.AllDirectories))
                {
                    File.SetAttributes(file, FileAttributes.Normal);
                }

                Directory.Delete(temp, true);
            }
        }
    }

    private sealed class Fake(Func<HttpRequestMessage, CancellationToken, Task<HttpResponseMessage>> f) : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken ct) => f(request, ct);
    }
}
