// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Four converging gates over replayable observations, with no model authority over progress.</summary>
public static class StoryDirector
{
    public static StoryTurn Step(WorldChronicle w, StoryView v, string command)
    {
        var (verb, args) = Split(command); var l = v.Locale;
        if (!w.Heroes.TryGetValue(v.Character, out var a))
        {
            if (w.Heroes.Count >= WorldChronicle.MaxHeroes) return Note(l.Text("story.full"));
            w.Heroes.Add(v.Character, a = new() { Anchor = v.MapKey, Profession = v.Profession });
        }

        var b = w.EnsureBlueprint();
        w.Witnesses.Seed(b);
        w.Witnesses.Meet(v, w.Genre.CourierMinutes);
        w.Witnesses.Deliver(v.Now, w.Genre.CourierMinutes);
        Battle(w, v, a);
        a.LastEdition = w.Edition;
        Advance(w, v, a);
        var earned = QuestBoard.Observe(a, v, verb);
        var region = b.Region(WorldBlueprint.MapId(v.MapKey), v.MapName, l);
        StoryTurn t;
        switch (verb)
        {
            case "genre":
                if (!v.CanDirect) { t = Note(l.Text("story.founder")); break; }
                if (!GenreProfile.TrySelect(args, w.Genre, out var g, out var genre)) { t = Note(l.Text("story.badGenre")); break; }
                Archive(w, a);
                w.Genre = g; w.GenreName = genre; w.Blueprint = WorldBlueprint.Create(w.Lore, g);
                t = Bridge(w,v,a,l.Text("story.genre", l.Genre(w),g.Action,g.Discovery,g.Mystery,g.Survival,l.Text("route." + g.Route)), true);
                break;
            case "theme":
                if (!v.CanDirect) { t = Note(l.Text("story.founder")); break; }
                if (args.Length is 0 or > 180 || Encoding.UTF8.GetByteCount(args) > 600) { t = Note(l.Text("story.badTheme")); break; }
                Archive(w,a);
                w.Lore = args; w.Blueprint = WorldBlueprint.Create(args,w.Genre);
                t = Bridge(w,v,a,l.Text("story.rewrite"), true);
                break;
            case "chapter":
                if (a.Chapter != 4) { t = Note(l.Text("story.needSeal")); break; }
                a = new() { Anchor = v.MapKey, Book = a.Book + 1, Profession = v.Profession, LastEdition = w.Edition,
                    BookStartKills = a.Kills, Seals = a.Seals, LastCommission = a.LastCommission, Kills = a.Kills, LastSample = a.LastSample,
                    CombatEpoch = a.CombatEpoch, LastCombatMark = a.LastCombatMark, Nemeses = a.Nemeses, Assignment = a.Assignment, Offer = a.Offer, OfferKey = a.OfferKey };
                w.Heroes[v.Character] = a;
                t = Bridge(w,v,a,l.Text("story.newVolume")); break;
            case "inspect": case "listen": case "record":
                if (a.Observed.Count < 48) a.Observed.Add(v.MapKey);
                a.Evidence |= verb == "inspect" ? 1 : verb == "listen" ? 2 : 4;
                a.Beats = Math.Min(100000,a.Beats+1);
                if (a.Pressure > 70) a.Respite = 3;
                if (a.Respite > 0) { a.Respite--; a.Pressure = Math.Max(0, a.Pressure-20); }
                Advance(w,v,a, verb == "record");
                t = Bridge(w,v,a,l.Text("story."+verb,region.Landmark)); break;
            case "pledge": case "keep": case "break":
                if (verb != "pledge" && !a.Pledged) { t = Note(l.Text("story.needOath")); break; }
                a.Pledged = true;
                if (verb != "pledge" && !a.Accounted)
                {
                    a.Kept = verb == "keep"; a.Accounted = true;
                    w.Witnesses.Publish(v,"",8,w.Genre.CourierMinutes,a.Kept ? "oathKept" : "oathBroken",null);
                }
                Advance(w,v,a);
                t = Bridge(w,v,a,l.Text(!a.Accounted ? "story.pledge" : a.Kept ? "story.keep" : "story.break")); break;
            case "aftermath":
                t = Bridge(w,v,a,l.Text(a.Pressure >= 70 ? "story.high" : "story.quiet")); break;
            case "commission":
                if (a.Assignment is { } opened) { t = Note(l.Text("quest.already", QuestBoard.Describe(opened.Kind,l))); break; }
                if (a.Offer == null) { a.Offer=QuestBoard.Select(w,a,v); a.OfferKey=Guid.NewGuid(); }
                var offer = QuestBoard.Describe(a.Offer,l);
                t = new("actor","quartermaster",l.Text("quest.offer",offer),[offer,region.Landmark],true); break;
            case "accept":
                t = QuestBoard.Accept(w,a,v); break;
            case "perform":
                if (args is not ("party" or "nearby") || v.Speakers.FirstOrDefault(s => s.Companion) is not { } actor) { t = Note(l.Text("story.noBot")); break; }
                t = new("companion",actor.Key,l.Text(actor.Stance == "skeptic" ? "npc.botSkeptic" : "npc.botGuide"),
                    Facts(w,v,actor,w.Witnesses.PublicFor(v,actor,true)),true,PublicScene:true); break;
            case "talk": case "companion": case "scene": case "memories":
                t = Talk(w,v,a,verb,args); break;
            case "ties":
                var links = v.Speakers.Where(s => w.Witnesses.Nodes.ContainsKey(s.Key)).SelectMany(s => w.Witnesses.Nodes[s.Key].Links
                    .Where(p => w.Witnesses.Nodes.ContainsKey(p.Key)).Select(p =>
                    {
                        var kind = p.Value.Kind switch { "old feud" => "feud", "uneasy truce" => "truce", "secret pact" => "pact", _ => p.Value.Kind };
                        var label = b.Cast.FirstOrDefault(x => x.Key == p.Key)?.Name.In(l) ?? w.Witnesses.Nodes[p.Key].Name;
                        return $"{WorldLens.Name(b,s,l)} → {label} · {l.Text("tie."+kind)} ({p.Value.Weight})";
                    })).Distinct().ToArray();
                t = Note(links.Length > 0 ? string.Join("\n",links) : l.Text("story.noTies")); break;
            case "status": case "start":
                t = Note(Summary(w,v,a)); break;
            default:
                t = Note(l.Text("story.help")); break;
        }

        return t with { Panel = Panel(w,v,a), Text = earned ? t.Text + "\n\n" + l.Text("quest.done") : t.Text };
    }

    public static ChroniclePanel Panel(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a)
    {
        var l = v.Locale; var b = w.EnsureBlueprint(); var r = b.Region(WorldBlueprint.MapId(v.MapKey),v.MapName,l);
        return new(l.Text("story.formatTitle", a.Book,w.Edition,b.Title(a.Chapter,l)), l.Text("story.world",r.Name,r.Landmark,r.Faction),
            l.Text("story.goal",a.Assignment is { } job ? QuestBoard.Describe(job.Kind,l) : Objective(w,v,a)));
    }

    private static string Summary(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a)
    {
        var l = v.Locale; var b = w.EnsureBlueprint(); var h = Panel(w,v,a);
        var r = b.Region(WorldBlueprint.MapId(v.MapKey),v.MapName,l);
        var p = a.Respite > 0 ? "relax" : a.Pressure >= 70 ? "peak" : a.Pressure >= 40 ? "sustain" : "build";
        var lines = new List<string> { h.Title,h.World,h.Objective,b.ConflictAt(a.Chapter,l),r.Crisis,
            l.Text("story.spine",l.Text("story.prof"+Math.Clamp(a.Profession>>4,0,3)),l.Text("pace."+p),a.Seals) };
        if (w.Legacies.TryGetValue(v.Family,out var legacy))
            lines.Add(l.Text("story.family",l.Text(legacy is "kept" or "A predecessor restored the bell." ? "story.legacyKept" : "story.legacyBroken")));
        if (a.Nemeses.Values.OrderBy(n => n.Avenged).ThenByDescending(n => n.Last).FirstOrDefault() is { } n)
            lines.Add(l.Text("story.nemesis",ThreatRegistry.Epithet(n.Monster,n.Region,l),n.Rebuffs,l.Text(n.Avenged ? "story.nemesisDone" : "story.nemesisLive")));
        return string.Join("\n",lines);
    }

    private static StoryTurn Talk(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a, string verb, string words)
    {
        var l = v.Locale; var b = w.EnsureBlueprint();
        var npc = verb == "companion" ? v.Speakers.FirstOrDefault(s => s.Companion) : v.Speakers.FirstOrDefault(s => !s.Companion);
        if (npc == null) return Note(l.Text(verb == "companion" ? "story.noBot" : "story.noNpc"));
        var memories = verb == "scene" ? w.Witnesses.PublicFor(v,npc,true) : w.Witnesses.Recall(v,npc);
        if (verb == "memories") return Note(memories.Length > 0 ? string.Join("\n",memories) : l.Text("story.noMemory"));
        var partner = verb == "scene" ? v.Speakers.FirstOrDefault(s => s.Key != npc.Key) :
            verb == "talk" && v.PermitInterjection ? v.Speakers.FirstOrDefault(s => s.Companion) : null;
        if (verb == "scene" && partner == null) return Note(l.Text("story.noPartner"));
        if (a.Consulted.Count < 24) a.Consulted.Add(npc.Key);
        if (!npc.Companion) a.WitnessStances.Add(npc.Stance);
        if (verb == "scene" && partner is { Companion:false })
        {
            if (a.Consulted.Count < 24) a.Consulted.Add(partner.Key);
            a.WitnessStances.Add(partner.Stance);
        }

        Advance(w,v,a);
        var line = WorldLens.Name(b,npc,l) + " · " + WorldLens.Greeting(b,npc,l) + (memories.Length == 0 ? "" : "\n" + memories[0]);
        var digest = words.Length > 0 && verb is "talk" or "companion" ? w.Witnesses.WriteLetter(v,npc,words) : null;
        return new(verb == "companion" ? "companion" : "actor",npc.Key,line,Facts(w,v,npc,memories),true,partner?.Key,
            partner == null ? null : Facts(w,v,partner,w.Witnesses.PublicFor(v,partner,true)),verb == "scene",Digest:digest);
    }

    private static string[] Facts(WorldChronicle w, StoryView v, StorySpeaker s, IEnumerable<string> memories) =>
        new[] { v.Locale.Text("story.speak",WorldLens.Name(w.EnsureBlueprint(),s,v.Locale)), WorldLens.Persona(w.EnsureBlueprint(),s,v.Locale) }
            .Concat(memories).ToArray();

    private static void Battle(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a)
    {
        var same = a.CombatEpoch == v.Combat.Epoch; var before = same ? a.LastSample : 0; var delta = Math.Max(0,v.Combat.Kills-before);
        if (!same) a.LastCombatMark = 0;
        a.CombatEpoch = v.Combat.Epoch; a.LastSample = Math.Max(before,v.Combat.Kills);
        a.Kills = (int)Math.Min(100000,(long)a.Kills+delta);
        if (delta > 0) a.Pressure = Math.Min(100,a.Pressure+w.Genre.PressureStep*Math.Min(delta,16));
        if (v.Combat.BossAt > before) a.EarlyBoss ??= v.Combat.Boss;
        foreach (var mark in v.Combat.Marks ?? [])
        {
            if (mark.Sequence <= a.LastCombatMark) continue;
            a.LastCombatMark = mark.Sequence;
            var site = mark.Site == v.MapKey ? v : v with { MapKey = mark.Site, Speakers = [] };
            a.Nemeses.TryGetValue(mark.MonsterId,out var previous);
            if (mark.Kind == CombatMarkKind.Victory)
            {
                if (mark.Strong) { a.EarlyBoss ??= mark.MonsterId.ToString(System.Globalization.CultureInfo.InvariantCulture);
                    w.Witnesses.Publish(site,"",9,w.Genre.CourierMinutes,"victory",mark.MonsterId); }
                if (previous is { Avenged:false })
                {
                    a.Nemeses[mark.MonsterId] = previous with { Avenged = true, Last = v.Now };
                    w.Witnesses.Publish(site,"",10,w.Genre.CourierMinutes,"revenge",mark.MonsterId);
                }
                continue;
            }
            if (previous == null && a.Nemeses.Count >= 16) a.Nemeses.Remove(a.Nemeses.Values.OrderByDescending(x => x.Avenged).ThenBy(x => x.Last).First().Monster);
            var next = new WorldChronicle.Nemesis(mark.MonsterId,previous?.Region ?? mark.Site,
                Math.Min(999,(previous?.Rebuffs ?? 0)+(mark.Kind == CombatMarkKind.Defeat ? 1 : 0)), Math.Min(999,(previous?.Clashes ?? 0)+1),false,v.Now);
            a.Nemeses[mark.MonsterId] = next;
            if (previous == null || previous.Avenged || mark.Kind == CombatMarkKind.Defeat && next.Rebuffs % 3 == 1)
                w.Witnesses.Publish(site,"",8,w.Genre.CourierMinutes,mark.Kind == CombatMarkKind.Defeat ? "fall" : "clash",mark.MonsterId);
        }
        if (v.VisibleRelic != null && a.LastRelic != v.VisibleRelic && v.Speakers.Length > 0)
        {
            a.LastRelic = v.VisibleRelic;
            w.Witnesses.Publish(v,v.VisibleRelic,6,w.Genre.CourierMinutes,"relic",null);
        }
    }

    private static void Advance(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a, bool record = false)
    {
        if (a.Chapter == 0 && (a.Evidence != 0 || a.Consulted.Count > 0 || a.EarlyBoss != null)) a.Chapter = 1;
        if (a.Chapter == 1)
        {
            var proof = w.Genre.Route switch
            {
                "action" => a.Kills-a.BookStartKills >= w.Genre.EncounterThreshold, "discovery" => a.Observed.Count >= 2,
                "mystery" => a.WitnessStances.Count >= 2, _ => a.Pledged && a.Kills > a.BookStartKills,
            };
            if (proof || a.Evidence == 7 || a.EarlyBoss != null) a.Chapter = 2;
        }
        if (a.Chapter == 2 && a.Accounted) a.Chapter = 3;
        if (a.Chapter == 3 && (record || a.Observed.Contains(v.MapKey)) && (a.Evidence & 4) != 0)
        {
            a.Chapter = 4; w.Confluences++; w.Legacies[v.Family] = a.Kept ? "kept" : "broken";
            w.Witnesses.Publish(v,"",10,w.Genre.CourierMinutes,a.Kept ? "oathKept" : "oathBroken",null);
        }
    }

    private static void Archive(WorldChronicle w, WorldChronicle.HeroArc a)
    {
        w.Archives.Add($"{w.Edition}: {w.Lore} [{w.GenreName}; {w.EnsureBlueprint().Acts[a.Chapter].Title.En}]");
        if (w.Archives.Count > 12) w.Archives.RemoveAt(0);
        w.Edition++; w.Witnesses.RetireSeeds(w.Edition);
    }

    private static string Objective(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a) => a.Chapter switch
    {
        0 => v.Locale.Text("story.objectiveIntro"),
        1 => v.Locale.Text(w.Genre.Route switch { "action" => "story.objectiveAction", "discovery" => "story.objectiveExplore",
            "mystery" => "story.objectiveMystery", _ => "story.objectiveSurvive" }, w.Genre.EncounterThreshold) + v.Locale.Text("story.objectivePity"),
        2 => v.Locale.Text("story.objectiveOath"), 3 => v.Locale.Text("story.objectiveRecord"), _ => v.Locale.Text("story.objectiveDone"),
    };

    private static StoryTurn Bridge(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a, string line, bool genesis = false) =>
        new(genesis ? "genesis" : "director",genesis ? "genesis" : "director",line,[w.EnsureBlueprint().Title(a.Chapter,v.Locale),Objective(w,v,a),w.EnsureBlueprint().ConflictAt(a.Chapter,v.Locale)],true,MakeBlueprint:genesis);
    private static StoryTurn Note(string t) => new("notice","ledger",t,[]);
    public static (string Verb,string Args) Split(string command)
    {
        var input = command.Trim(); var space = input.IndexOf(' ');
        return space < 0 ? (input.ToLowerInvariant(),"") : (input[..space].ToLowerInvariant(),input[(space+1)..].Trim());
    }
}
