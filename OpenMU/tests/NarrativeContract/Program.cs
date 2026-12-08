using System.Buffers.Binary;
using System.Text;
using System.Text.Json;
using MUnique.OpenMU.GameLogic.Narrative;

namespace NarrativeContract;

internal static class Program
{
    internal static readonly StorySpeaker Ana = new("ana", "Ana", "keeper"), Beren = new("beren", "Beren", "skeptic");
    internal static readonly DateTimeOffset Noon = new(2026, 1, 1, 12, 0, 0, TimeSpan.Zero);
    private static int assertions;

    internal static StoryView View(string map = "0", string family = "house", Guid hero = default, params StorySpeaker[] speakers) =>
        new(family, hero, true, map, "Town" + map, ["2", "1"], speakers, 23, "en", Noon, new());

    internal static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
        Interlocked.Increment(ref assertions);
    }

    private static async Task Main(string[] args)
    {
        if (args.Length == 2 && args[0] == "--native-request")
        {
            var packet = File.ReadAllBytes(args[1]);
            Check(StoryWire.TryRequest(packet, out var id, out var cmd) && id == 1 &&
                StoryWire.SplitLocale(cmd, out var l, out var words) && l == "zh-CN" && words == "talk 海潮🎐",
                "Native locale and request decoding");
            Console.WriteLine("Native → C# request accepted.");
            return;
        }

        if (args is ["--export-prefix", var target])
        {
            ExportPrefixes(target);
            return;
        }

        GenresAndSpine();
        EpistemicIsolation();
        Wire(args.FirstOrDefault());
        await Storage();
        await ClusterChecks.Run();
        await UpgradeChecks.Run();
        Console.WriteLine($"{assertions} assertions passed: climax/rewrite/lineage, rumors and concurrent isolation, CAS, atomic self-healing, provider/timeout/cache and wire.");
    }

    private static void ExportPrefixes(string target)
    {
        var utf8 = new UTF8Encoding(false);
        var view = View() with { Language = "zh-CN" };
        var world = new WorldChronicle();
        var turn = StoryDirector.Step(world, view, "inspect");
        foreach (var (profile, window) in new[] { ("auto", 8192), ("compact", 4096), ("extended", 32768), ("static", 32768) })
        {
            var minTokens = profile == "static" ? NarrativePrefixPolicy.DefaultCacheThresholdTokens : 0;
            var built = PromptBook.Build(world, view, turn, string.Empty, window, profile, minTokens)
                ?? throw new InvalidOperationException("Failed to export prefix profile: " + profile);
            File.WriteAllText(target + "." + profile + ".txt", built.Prefix, utf8);
        }

        var rewritten = new WorldChronicle();
        StoryDirector.Step(rewritten, view, "theme 深海潮汐吞没苍穹");
        StoryDirector.Step(rewritten, view, "genre 雨夜邮差歌剧 | 15,75,95,20");
        var patchJson = JsonSerializer.Serialize(new
        {
            faction = "铜誓守藏会",
            acts = Enumerable.Range(0, 4).Select(i => new { index = i, title = "潮中残碑" + i, conflict = "两岸守望者争夺航路簿。" }),
            regions = new[] { new { id = 0, landmark = "铜色水钟", faction = "铜誓守藏会", crisis = "深潮越过旧路。" } },
            rumors = new[] { new { region = 0, line = "第一声钟在水底响起。" }, new { region = 2, line = "雪堂收到未署名的潮汐图。" } },
        });
        rewritten.Blueprint = rewritten.EnsureBlueprint() with
        {
            Generated = BlueprintPatch.Parse(patchJson, rewritten.EnsureBlueprint(), view.Locale),
        };
        var otherView = View("2", "other", Guid.NewGuid(), Beren) with { Language = "en", Now = Noon.AddHours(9) };
        var otherTurn = StoryDirector.Step(rewritten, otherView, "talk rewrite check");
        var afterRewrite = PromptBook.Build(rewritten, otherView, otherTurn, "rewrite check", 16384, "static", 4096)
            ?? throw new InvalidOperationException("Failed to export rewritten static prefix.");
        File.WriteAllText(target + ".static-rewritten.txt", afterRewrite.Prefix, utf8);
    }

    private static void GenresAndSpine()
    {
        Check(GenreProfile.TryParse("蒸汽推理与探索", out var mix) && mix.Discovery > mix.Action && mix.Mystery > mix.Survival, "Genre blends");
        Check(!GenreProfile.TryParse("1,2,3,101", out _) && !GenreProfile.TryParse("-1,2,3,4", out _), "Weight range");
        var custom = new WorldChronicle(); var x = View();
        StoryDirector.Step(custom, x, "genre 雨夜邮差歌剧 | 15,75,95,20");
        Check(custom.GenreName == "雨夜邮差歌剧" && custom.Genre.Mystery == 95 && custom.Genre.Route == "mystery", "Open-vocabulary titles bind to exact mechanics");
        var firstStyle = PromptBook.Build(custom, x, new("director", "director", "", []), "", 4096)!;
        StoryDirector.Step(custom, x, "genre 月亮收租人的挽歌");
        var secondStyle = PromptBook.Build(custom, x, new("director", "director", "", []), "", 4096)!;
        Check(custom.GenreName == "月亮收租人的挽歌" && custom.Genre.Mystery == 95 && firstStyle.Hash != secondStyle.Hash, "Unfamiliar prose is saved without changing weights, and invalidates its own prefix");
        var edition = custom.Edition; StoryDirector.Step(custom, x, "genre mist | 0,2,3,101");
        Check(custom.Edition == edition && !GenreProfile.TrySelect("1,2,3,101", custom.Genre, out _, out _) && !GenreProfile.TrySelect("mist | duel,duel", custom.Genre, out _, out _), "Invalid mechanics never silently become a style name");
        var a = new WorldChronicle(); var b = new WorldChronicle();
        StoryDirector.Step(a, x, "genre action"); StoryDirector.Step(b, x, "genre mystery");
        Check(a.Genre.EncounterThreshold < b.Genre.EncounterThreshold && a.Genre.CourierMinutes > b.Genre.CourierMinutes, "Active mechanics differ");
        foreach (var w in new[] { a, b }) StoryDirector.Step(w, x, "inspect");
        var battle = x with { Combat = new(a.Genre.EncounterThreshold, null, Guid.NewGuid()) };
        StoryDirector.Step(a, battle, "status"); StoryDirector.Step(a, battle, "status");
        StoryDirector.Step(b, battle, "status");
        Check(a.Heroes[x.Character].Chapter == 2 && b.Heroes[x.Character].Chapter == 1, "Same facts, different branches");
        Check(a.Heroes[x.Character].Kills == a.Genre.EncounterThreshold, "Superseded job cannot double-charge a battle sample");
        var stranger = x with { CanDirect = false }; StoryDirector.Step(a, stranger, "theme overwritten");
        Check(a.Lore != "overwritten", "Non-founder authorization");
        int old = a.Edition; StoryDirector.Step(a, x, "theme The deep sea wakes");
        Check(a.Edition > old && a.Archives.Count > 0 && a.Heroes[x.Character].Chapter == 2, "Rewrite archives without deleting progress");
        foreach (var genre in new[] { "action", "survival", "mystery", "discovery" })
        {
            var w = new WorldChronicle(); StoryDirector.Step(w, x, "genre " + genre);
            foreach (var command in new[] { "pledge", "keep", "inspect", "listen", "record" }) StoryDirector.Step(w, x, command);
            Check(w.Heroes[x.Character].Chapter == 4 && w.Confluences == 1, "Local pity path works without a monster, item, or NPC");
            StoryDirector.Step(w, x, "record"); Check(w.Confluences == 1, "Confluence not credited twice");
            w.Heroes.Remove(x.Character);
            var heir = x with { Character = Guid.NewGuid() };
            Check(StoryDirector.Step(w, heir, "status").Text.Contains("predecessor"), "Deleted hero leaves a family seal");
            Check(!StoryDirector.Step(w, heir with { Character = Guid.NewGuid(), Family = "other" }, "status").Text.Contains("predecessor"), "Other family cannot see seal");
        }
        var jobs = new WorldChronicle(); StoryDirector.Step(jobs, x, "commission"); StoryDirector.Step(jobs, x, "accept");
        foreach (var command in new[] { "inspect", "listen", "record", "record" }) StoryDirector.Step(jobs, x, command);
        Check(jobs.Heroes[x.Character].Seals == 1 && jobs.Heroes[x.Character].Assignment == null, "Pity dossier grants exactly one non-economic seal");
        StoryDirector.Step(jobs, x, "pledge"); StoryDirector.Step(jobs, x, "keep"); StoryDirector.Step(jobs, x, "chapter");
        Check(jobs.Heroes[x.Character].Book == 2 && jobs.Heroes[x.Character].Seals == 1 && jobs.Heroes[x.Character].Chapter == 0, "Convergence reopens next volume with a legacy, not free completion");
        var leap = new WorldChronicle(); StoryDirector.Step(leap, x with { Combat = new(1, "Selupan", Guid.NewGuid(), 1) }, "status");
        Check(leap.Heroes[x.Character].Chapter == 2, "Out-of-order boss kill bridges to oath");
        Check(WorldLens.Region("蒸汽魔法", "Lorencia") != WorldLens.Region("深海古神", "Lorencia"), "Existing map gets distinct world projection");
    }

    private static void EpistemicIsolation()
    {
        var w = new WorldChronicle(); var v = View("0", "alpha", Guid.NewGuid(), Ana);
        var remote = View("1", "other", Guid.NewGuid(), Beren);
        var ally = v with { Character = Guid.NewGuid() };
        w.Witnesses.Meet(v); w.Witnesses.Meet(remote);
        w.Witnesses.WriteLetter(v, Ana, "private-name"); w.Witnesses.WriteLetter(v, Ana, "I counted seven", true); w.Witnesses.Publish(v, "the iron seal cracked", 9, 2);
        Check(w.Witnesses.Recall(v, Ana).Any(s => s.Contains("private-name")) && !w.Witnesses.Recall(ally, Ana).Any(s => s.Contains("private-name")), "Private dialogue isolated within a family");
        Check(w.Witnesses.Recall(v, Ana).Any(s => s.Contains("I replied: I counted seven")) && !w.Witnesses.Recall(ally, Ana).Any(s => s.Contains("seven")), "Both sides of a private exchange are isolated");
        Check(w.Witnesses.Recall(v, Ana).Any(s => s.Contains("[your deed]")) && w.Witnesses.Recall(ally, Ana).Any(s => s.Contains("[your household]")), "Delivered memory distinguishes actor from a relative");
        var bot = new StorySpeaker("bot:01", "Mira", "skeptic", true); var onstage = v with { Speakers = [bot] };
        w.Witnesses.Meet(onstage); w.Witnesses.WriteLetter(onstage, bot, "do-not-broadcast");
        var stage = StoryDirector.Step(w, onstage, "perform party");
        Check(stage.Generate && stage.Speaker == bot.Key && !stage.Evidence.Any(s => s.Contains("do-not-broadcast")), "Public bot line never includes private correspondence");
        Check(!StoryDirector.Step(w, onstage, "perform arbitrary free text").Generate && !StoryDirector.Step(w, v, "perform nearby").Generate, "Public performance requires a bounded channel and actual companion");
        Check(w.Witnesses.Recall(v, Ana).Any(s => s.StartsWith("Witnessed:")) && w.Witnesses.Recall(remote, Beren).Length == 0, "No remote omniscience");
        w.Witnesses.Deliver(Noon.AddMinutes(5), 2); Check(w.Witnesses.Recall(remote, Beren).Length == 0, "Road delay enforced");
        w.Witnesses.Deliver(Noon.AddMinutes(6), 2); var news = w.Witnesses.Recall(remote with { Now = Noon.AddMinutes(6) }, Beren);
        Check(news.Length == 1 && news[0].StartsWith("Heard (") && !news[0].Contains("private"), "Delivered rumor labeled and attenuated");
        w.Witnesses.Deliver(Noon.AddHours(3), 2); Check(w.Witnesses.Post.Count == 0, "Cyclic links quiesce");
        Check(w.Witnesses.Nodes[Beren.Key].Links[Ana.Key].Weight != -25, "Relationship evolves on delivery");
    }

    private static async Task Storage()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-narrative-test-" + Guid.NewGuid().ToString("N"));
        var restoreRoot = Path.Combine(Path.GetTempPath(), "openmu-narrative-restore-" + Guid.NewGuid().ToString("N"));
        try
        {
            var store = new ChronicleStore(root);
            Check(await store.ReadAsync("one", default) == null, "Empty volume");
            Check(await store.CommitAsync("one", 0, new() { Lore = "First bell" }, default), "Create slot");
            var snapshots = await Task.WhenAll(Enumerable.Range(0, 12).Select(_ => store.ReadAsync("one", default)));
            var results = await Task.WhenAll(snapshots.Select(w => Task.Run(() => store.CommitAsync("one", 1, new() { Lore = w!.Lore + "!" }, default))));
            Check(results.Count(x => x) == 1 && (await store.ReadAsync("one", default))!.Revision == 2, "Exactly one CAS winner");
            Check(await new ChronicleStore(root).ReadAsync("two", default) == null, "Slots isolated across reopen");
            var path = Directory.GetFiles(root, "*.json").Single();
            Check(File.Exists(path + ".sha256") && File.Exists(path + ".bak") && File.Exists(path + ".bak.sha256"), "Checksum and backup sidecars created without extra *.json");
            File.WriteAllText(path, "{broken");
            bool lost = false;
            try { await store.ReadAsync("one", default); } catch (JsonException) { lost = true; }
            Check(lost && File.ReadAllText(path) == "{broken", "No silent reset of damaged data on pure ReadAsync");

            var healed = await store.RecoverAsync("one", default);
            Check(healed is { Revision: 1, Lore: "First bell" } && store.HealedTimelines == 1 && File.ReadAllText(path + ".corrupt") == "{broken",
                "Verified .bak self-heals damaged primary under lock and quarantines corrupt payload");
            Check(Directory.GetFiles(root, "*.json").Length == 1, "Single *.json primary file invariant preserved after self-healing");

            await store.UpdateAsync("one", current =>
            {
                current!.Lore = "Second bell";
                return ValueTask.FromResult(new ChronicleStore.Change<bool>(true, current));
            }, default);
            var tamperedJson = File.ReadAllText(path).Replace("Second bell", "Tamper bell");
            File.WriteAllText(path, tamperedJson);
            bool checksumCaught = false;
            try { await store.ReadAsync("one", default); } catch (ChronicleIntegrity.IntegrityException) { checksumCaught = true; }
            Check(checksumCaught, "SHA-256 sidecar detects silent in-place JSON tamper");
            await store.UpdateAsync("one", current =>
            {
                Check(current!.Lore == "First bell", "UpdateAsync heals checksum-tampered primary from last verified backup");
                current.Lore = "Third bell";
                return ValueTask.FromResult(new ChronicleStore.Change<bool>(true, current));
            }, default);

            var snapshotFile = Path.Combine(restoreRoot, "chronicle.snapshot");
            var exported = await store.ExportBackupSnapshotAsync(snapshotFile, "pg-lsn-0/42", default);
            Check(exported.EntryCount == 1 && ChronicleBackupSnapshot.VerifyBundle(exported), "Point-in-time backup snapshot bundle verified");
            var targetDir = Path.Combine(restoreRoot, "restored");
            var restoredStore = new ChronicleStore(targetDir);
            var summary = await restoredStore.ImportBackupSnapshotAsync(snapshotFile, default);
            var restoredWorld = await restoredStore.ReadAsync("one", default);
            Check(summary is { ImportedCount: 1, DatabaseCheckpointTag: "pg-lsn-0/42" } && restoredWorld is { Lore: "Third bell" },
                "Database-aligned backup snapshot round-trips cleanly");
        }
        finally
        {
            if (Directory.Exists(root)) Directory.Delete(root, true);
            if (Directory.Exists(restoreRoot)) Directory.Delete(restoreRoot, true);
        }
    }

    private static void Wire(string? path)
    {
        var payload = string.Concat(Enumerable.Repeat("风🌊abc·", 80)) + "\nThe bell answers.";
        var pages = StoryWire.Pages(1, payload).ToArray();
        Check(pages.Length > 1 && pages[^1][12] == 1 && pages.SkipLast(1).All(p => p[12] == 0), "Chunk terminator");
        var strict = new UTF8Encoding(false, true);
        Check(string.Concat(pages.Select(p => strict.GetString(p, StoryWire.Header, p.Length - StoryWire.Header))) == payload, "Unicode preserved");
        foreach (var p in pages) Check(p[3] == StoryWire.Code && BinaryPrimitives.ReadUInt16BigEndian(p.AsSpan(1)) == p.Length, "Frame length and opcode");
        var panel = StoryWire.PanelFrame(1, new("第七卷 · 暮钟🎐", "勇者大陆 · 铜歌同盟", "当前目标：守誓"));
        Check(panel[5] == StoryWire.Panel && strict.GetString(panel, 13, panel.Length - 13) == "第七卷 · 暮钟🎐\n勇者大陆 · 铜歌同盟\n当前目标：守誓", "Typed localized status fixture");
        Check(!StoryWire.TryRequest(pages[0], out _, out _), "Server cannot interpret a reply as a command");
        Check(NarrativeText.Limit("ab🌊Z", 5) == "ab", "Do not slice a scalar");
        if (path != null)
        {
            File.WriteAllBytes(path, panel.Concat(pages.SelectMany(p => p)).ToArray());
            File.WriteAllText(path + ".txt", payload, new UTF8Encoding(false));
        }
    }
}
