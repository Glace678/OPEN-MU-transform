using System.Buffers.Binary;
using System.Text;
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
                StoryWire.SplitLocale(cmd,out var l,out var words) && l=="zh-CN" && words=="talk 海潮🎐", "Native locale and request decoding");
            Console.WriteLine("Native → C# request accepted."); return;
        }
        if (args is ["--export-prefix", var target])
        {
            var view = View() with {Language="zh-CN"};
            var world = new WorldChronicle();
            var turn = StoryDirector.Step(world,view,"inspect");
            foreach (var (profile,window) in new[] {("auto",8192),("compact",4096),("extended",32768)})
                File.WriteAllText(target+"."+profile+".txt",PromptBook.Build(world,view,turn,"",window,profile)!.Prefix,new UTF8Encoding(false));
            foreach (var n in new[] {1024,4096,8192})
                File.WriteAllText(target+".shared"+n+".txt",
                    PromptBook.Build(world,view,turn,"",65536,"shared",n)!.Prefix,new UTF8Encoding(false));
            return;
        }

        GenresAndSpine(); EpistemicIsolation(); Wire(args.FirstOrDefault()); await Storage(); await ClusterChecks.Run();
        await UpgradeChecks.Run();
        Console.WriteLine($"{assertions} assertions passed: climax/rewrite/lineage, rumors and concurrent isolation, CAS, provider/timeout/cache and wire.");
    }

    private static void GenresAndSpine()
    {
        Check(GenreProfile.TryParse("蒸汽推理与探索", out var mix) && mix.Discovery > mix.Action && mix.Mystery > mix.Survival, "Genre blends");
        Check(!GenreProfile.TryParse("1,2,3,101", out _) && !GenreProfile.TryParse("-1,2,3,4", out _), "Weight range");
        var custom = new WorldChronicle(); var x = View();
        StoryDirector.Step(custom,x,"genre 雨夜邮差歌剧 | 15,75,95,20");
        Check(custom.GenreName == "雨夜邮差歌剧" && custom.Genre.Mystery == 95 && custom.Genre.Route == "mystery","Open-vocabulary titles bind to exact mechanics");
        var firstStyle = PromptBook.Build(custom,x,new("director","director","",[]),"",4096)!;
        StoryDirector.Step(custom,x,"genre 月亮收租人的挽歌");
        var secondStyle = PromptBook.Build(custom,x,new("director","director","",[]),"",4096)!;
        Check(custom.GenreName == "月亮收租人的挽歌" && custom.Genre.Mystery == 95 && firstStyle.Hash != secondStyle.Hash,"Unfamiliar prose is saved without changing weights, and invalidates its own prefix");
        var edition=custom.Edition; StoryDirector.Step(custom,x,"genre mist | 0,2,3,101");
        Check(custom.Edition==edition && !GenreProfile.TrySelect("1,2,3,101",custom.Genre,out _,out _) && !GenreProfile.TrySelect("mist | duel,duel",custom.Genre,out _,out _),"Invalid mechanics never silently become a style name");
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
        foreach (var genre in new[] {"action", "survival", "mystery", "discovery"})
        {
            var w = new WorldChronicle(); StoryDirector.Step(w, x, "genre " + genre);
            foreach (var command in new[] {"pledge", "keep", "inspect", "listen", "record"}) StoryDirector.Step(w, x, command);
            Check(w.Heroes[x.Character].Chapter == 4 && w.Confluences == 1, "Local pity path works without a monster, item, or NPC");
            StoryDirector.Step(w,x,"record"); Check(w.Confluences == 1, "Confluence not credited twice");
            w.Heroes.Remove(x.Character);
            var heir = x with {Character = Guid.NewGuid()};
            Check(StoryDirector.Step(w,heir,"status").Text.Contains("predecessor"), "Deleted hero leaves a family seal");
            Check(!StoryDirector.Step(w,heir with { Character = Guid.NewGuid(), Family="other" },"status").Text.Contains("predecessor"), "Other family cannot see seal");
        }
        var jobs=new WorldChronicle(); StoryDirector.Step(jobs,x,"commission"); StoryDirector.Step(jobs,x,"accept");
        foreach(var command in new[]{"inspect","listen","record","record"}) StoryDirector.Step(jobs,x,command);
        Check(jobs.Heroes[x.Character].Seals==1 && jobs.Heroes[x.Character].Assignment==null,"Pity dossier grants exactly one non-economic seal");
        StoryDirector.Step(jobs,x,"pledge"); StoryDirector.Step(jobs,x,"keep"); StoryDirector.Step(jobs,x,"chapter");
        Check(jobs.Heroes[x.Character].Book==2 && jobs.Heroes[x.Character].Seals==1 && jobs.Heroes[x.Character].Chapter==0,"Convergence reopens next volume with a legacy, not free completion");
        var leap = new WorldChronicle(); StoryDirector.Step(leap,x with {Combat=new(1,"Selupan",Guid.NewGuid(),1)},"status");
        Check(leap.Heroes[x.Character].Chapter == 2, "Out-of-order boss kill bridges to oath");
        Check(WorldLens.Region("蒸汽魔法","Lorencia") != WorldLens.Region("深海古神","Lorencia"), "Existing map gets distinct world projection");
    }

    private static void EpistemicIsolation()
    {
        var w = new WorldChronicle(); var v = View("0","alpha",Guid.NewGuid(), Ana);
        var remote = View("1","other",Guid.NewGuid(), Beren);
        var ally = v with { Character = Guid.NewGuid() };
        w.Witnesses.Meet(v); w.Witnesses.Meet(remote);
        w.Witnesses.WriteLetter(v,Ana,"private-name"); w.Witnesses.WriteLetter(v,Ana,"I counted seven",true); w.Witnesses.Publish(v,"the iron seal cracked",9,2);
        Check(w.Witnesses.Recall(v,Ana).Any(s=>s.Contains("private-name")) && !w.Witnesses.Recall(ally,Ana).Any(s=>s.Contains("private-name")), "Private dialogue isolated within a family");
        Check(w.Witnesses.Recall(v,Ana).Any(s=>s.Contains("I replied: I counted seven")) && !w.Witnesses.Recall(ally,Ana).Any(s=>s.Contains("seven")),"Both sides of a private exchange are isolated");
        Check(w.Witnesses.Recall(v,Ana).Any(s=>s.Contains("[your deed]")) && w.Witnesses.Recall(ally,Ana).Any(s=>s.Contains("[your household]")),"Delivered memory distinguishes actor from a relative");
        var bot=new StorySpeaker("bot:01","Mira","skeptic",true); var onstage=v with { Speakers=[bot] };
        w.Witnesses.Meet(onstage); w.Witnesses.WriteLetter(onstage,bot,"do-not-broadcast");
        var stage=StoryDirector.Step(w,onstage,"perform party");
        Check(stage.Generate && stage.Speaker==bot.Key && !stage.Evidence.Any(s=>s.Contains("do-not-broadcast")),"Public bot line never includes private correspondence");
        Check(!StoryDirector.Step(w,onstage,"perform arbitrary free text").Generate && !StoryDirector.Step(w,v,"perform nearby").Generate,"Public performance requires a bounded channel and actual companion");
        Check(w.Witnesses.Recall(v,Ana).Any(s=>s.StartsWith("Witnessed:")) && w.Witnesses.Recall(remote,Beren).Length==0,"No remote omniscience");
        w.Witnesses.Deliver(Noon.AddMinutes(5),2); Check(w.Witnesses.Recall(remote,Beren).Length==0,"Road delay enforced");
        w.Witnesses.Deliver(Noon.AddMinutes(6),2); var news=w.Witnesses.Recall(remote with { Now=Noon.AddMinutes(6) },Beren);
        Check(news.Length==1 && news[0].StartsWith("Heard (") && !news[0].Contains("private"),"Delivered rumor labeled and attenuated");
        w.Witnesses.Deliver(Noon.AddHours(3),2); Check(w.Witnesses.Post.Count==0,"Cyclic links quiesce");
        Check(w.Witnesses.Nodes[Beren.Key].Links[Ana.Key].Weight != -25, "Relationship evolves on delivery");
    }

    private static async Task Storage()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-narrative-test-"+Guid.NewGuid().ToString("N"));
        try
        {
            var store = new ChronicleStore(root);
            Check(await store.ReadAsync("one",default)==null,"Empty volume");
            Check(await store.CommitAsync("one",0,new(),default),"Create slot");
            var snapshots=await Task.WhenAll(Enumerable.Range(0,12).Select(_=>store.ReadAsync("one",default)));
            var results=await Task.WhenAll(snapshots.Select(w=>Task.Run(()=>store.CommitAsync("one",1,w!,default))));
            Check(results.Count(x=>x)==1 && (await store.ReadAsync("one",default))!.Revision==2,"Exactly one CAS winner");
            Check(await new ChronicleStore(root).ReadAsync("two",default)==null,"Slots isolated across reopen");
            var path=Directory.GetFiles(root,"*.json").Single();
            var tampered = File.ReadAllText(path).Replace("\"Revision\":2", "\"Revision\":9", StringComparison.Ordinal);
            File.WriteAllText(path, tampered);
            Check((await store.ReadAsync("one",default))?.Revision == 1,"Valid JSON with stale SHA falls back");
            File.WriteAllText(path,"{broken");
            Check((await store.ReadAsync("one",default))?.Revision == 1,"Partial write recovers previous world");
            File.WriteAllText(path,"{\"Revision\":9,\"Edition\":\"wrong type\"}");
            Check((await store.ReadAsync("one",default))?.Revision == 1,"Typed legacy failure recovers previous world");
            using (var typedExport = new MemoryStream())
            {
                Check(await store.ExportAsync("one",typedExport,default),"Typed failure exports the valid backup");
                using var recovered = System.Text.Json.JsonDocument.Parse(typedExport.ToArray());
                Check(recovered.RootElement.GetProperty("world").GetProperty("Revision").GetInt64() == 1,
                    "Export never blesses an invalid legacy payload with a new checksum");
            }

            File.WriteAllText(path,"{\"Revision\":9,\"Heroes\":null}");
            Check((await store.ReadAsync("one",default))?.Revision == 1,"Invalid null state also recovers");
            using var export = new MemoryStream();
            Check(await store.ExportAsync("one",export,default) && export.Length > 0,"Export covers verified recovery");
            File.WriteAllBytes(path, export.ToArray());
            Check((await store.ReadAsync("one",default))?.Revision == 1,"Export round trips");
            File.WriteAllText(path+".previous","{broken");
            File.WriteAllText(path,"{broken");
            bool lost=false;
            try { await store.ReadAsync("one",default); }
            catch (Exception error) when (error is System.Text.Json.JsonException or InvalidDataException) { lost=true; }
            Check(lost && File.ReadAllText(path)=="{broken","Two corrupt generations fail closed");
        }
        finally { if(Directory.Exists(root)) Directory.Delete(root,true); }
    }

    private static void Wire(string? path)
    {
        var payload=string.Concat(Enumerable.Repeat("风🌊abc·",80))+"\nThe bell answers.";
        var pages=StoryWire.Pages(1,payload).ToArray();
        Check(pages.Length>1 && pages[^1][12]==1 && pages.SkipLast(1).All(p=>p[12]==0),"Chunk terminator");
        var strict=new UTF8Encoding(false,true);
        Check(string.Concat(pages.Select(p=>strict.GetString(p,StoryWire.Header,p.Length-StoryWire.Header)))==payload,"Unicode preserved");
        foreach(var p in pages) Check(p[3]==StoryWire.Code && BinaryPrimitives.ReadUInt16BigEndian(p.AsSpan(1))==p.Length,"Frame length and opcode");
        var panel=StoryWire.PanelFrame(1,new("第七卷 · 暮钟🎐","勇者大陆 · 铜歌同盟","当前目标：守誓"));
        Check(panel[5]==StoryWire.Panel && strict.GetString(panel,13,panel.Length-13)=="第七卷 · 暮钟🎐\n勇者大陆 · 铜歌同盟\n当前目标：守誓","Typed localized status fixture");
        Check(!StoryWire.TryRequest(pages[0],out _,out _),"Server cannot interpret a reply as a command");
        Check(NarrativeText.Limit("ab🌊Z",5)=="ab","Do not slice a scalar");
        if(path!=null) { File.WriteAllBytes(path,panel.Concat(pages.SelectMany(p=>p)).ToArray()); File.WriteAllText(path+".txt",payload,new UTF8Encoding(false)); }
    }
}
