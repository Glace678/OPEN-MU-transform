// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>A converging four-act spine over authoritative observations. Model prose cannot complete a gate.</summary>
public static class StoryDirector
{
    public const string Help = "status · genre action|discovery|mystery|survival or A,D,M,S (0..100) · theme <world> · commission · accept · chapter · inspect · listen · record · talk <words> · scene · companion <words> · audience on|off · perform party|nearby · pledge · keep · break · ties · memories · classic";
    private static readonly string[] ActNames = ["The lost road", "Three proofs", "The unanswered oath", "The confluence", "The returning bell"];

    public static StoryTurn Step(WorldChronicle world, StoryView v, string command)
    {
        var (verb, args) = Split(command);
        if (!world.Heroes.TryGetValue(v.Character, out var arc))
        {
            if (world.Heroes.Count >= WorldChronicle.MaxHeroes) return Notice("This chronicle is full. Choose another timeline.");
            arc = new() { Anchor = v.MapKey, LastEdition = world.Edition, Profession = v.Profession };
            world.Heroes.Add(v.Character, arc);
        }

        world.Witnesses.Meet(v);
        world.Witnesses.Deliver(v.Now, world.Genre.CourierMinutes);
        var prior = v.Combat.Epoch == arc.CombatEpoch ? arc.LastSample : 0;
        var delta = Math.Max(0, v.Combat.Kills - prior);
        arc.CombatEpoch = v.Combat.Epoch;
        arc.LastSample = Math.Max(prior, v.Combat.Kills);
        arc.Kills = (int)Math.Min(100000, (long)arc.Kills + delta);
        if (v.Combat.BossAt > prior) arc.EarlyBoss ??= v.Combat.Boss;
        if (delta > 0)
        {
            arc.Pressure = Math.Min(100, arc.Pressure + world.Genre.PressureStep * Math.Min(delta, 16));
            if (v.Combat.Boss != null && v.Combat.BossAt > prior) world.Witnesses.Publish(v, "A returning traveller carried news of victory over " + v.Combat.Boss, 9, world.Genre.CourierMinutes);
        }

        if (v.VisibleRelic != null && arc.LastRelic != v.VisibleRelic && v.Speakers.Length > 0)
        {
            arc.LastRelic = v.VisibleRelic;
            world.Witnesses.Publish(v, "A traveller bore " + v.VisibleRelic + " before the witnesses.", 6, world.Genre.CourierMinutes);
        }

        if (arc.LastEdition != world.Edition) arc.LastEdition = world.Edition; // Preserve achieved gates and every concrete asset.
        Advance(world, v, arc);
        QuestBoard.Observe(arc, v, verb);
        switch (verb)
        {
            case "commission":
                arc.Offer ??= QuestBoard.Select(world.Genre);
                return new("actor", "quartermaster", "An unsigned commission: " + QuestBoard.Describe(arc.Offer) + " Use accept to undertake it.",
                    ["Offer a reachable commission; do not announce a reward or completion."], true);
            case "accept": return QuestBoard.Accept(world, arc, v);
            case "chapter":
                if (arc.Chapter != 4) return Notice("Earn the current chapter's seal first.");
                var previous = arc;
                arc = new() { Anchor = v.MapKey, Book = previous.Book + 1, Profession = v.Profession, LastEdition = world.Edition,
                    BookStartKills = previous.Kills, Seals = previous.Seals, LastCommission = previous.LastCommission, Kills = previous.Kills,
                    LastSample = previous.LastSample, CombatEpoch = previous.CombatEpoch };
                world.Heroes[v.Character] = arc;
                return Director(world, v, arc, "A new witness arrives bearing the last volume's broken seal.");
            case "aftermath":
                return Director(world, v, arc, arc.Pressure >= 70 ? "At the edge of your last battle the bell tolls for a truce." :
                    "As the field grows quiet, a road-mark in the dust points back to your chapter.");
            case "genre":
                if (!v.CanDirect) return Notice("Only the founder of this timeline may change its genre.");
                if (!GenreProfile.TrySelect(args, world.Genre, out var genre, out var label)) return Notice("Choose a genre or use a name | action,discovery,mystery,survival (each 0–100).");
                Archive(world, arc);
                world.Genre = genre; world.GenreName = label;
                return Director(world, v, arc, $"{label}: {genre.Action}/{genre.Discovery}/{genre.Mystery}/{genre.Survival}. The chapter follows the {genre.Route} route. Existing proofs still count.", "genesis");
            case "theme":
                if (!v.CanDirect) return Notice("Only the founder of this timeline may rewrite its world.");
                if (args.Length is 0 or > 280) return Notice("Give this world a premise of 1 to 280 characters.");
                Archive(world, arc);
                world.Lore = args;
                return Director(world, v, arc, "The place names on the map remain; their allegiances have changed.", "genesis");
            case "inspect": case "listen": case "record":
                arc.Observed.Add(v.MapKey);
                arc.Evidence |= verb == "inspect" ? 1 : verb == "listen" ? 2 : 4;
                arc.Beats = Math.Min(100000, arc.Beats + 1);
                if (arc.Pressure > 70) arc.Respite = 2;
                if (arc.Respite > 0) { arc.Respite--; arc.Pressure = Math.Max(0, arc.Pressure - 20); }
                Advance(world, v, arc);
                return Director(world, v, arc, verb switch
                {
                    "inspect" => "You traced the missing notch on the old road marker.",
                    "listen" => "Three bells ought to answer here; you heard only two.",
                    _ => "Your tracing is now in the chapter ledger. No inventory item can be lost.",
                });
            case "pledge": case "keep": case "break":
                if (verb != "pledge" && !arc.Pledged) return Notice("An oath needs to be sworn before it can be kept or broken.");
                arc.Pledged = true;
                if (verb != "pledge")
                {
                    arc.Kept = verb == "keep";
                    arc.Accounted = true;
                    world.Witnesses.Publish(v, arc.Kept ? "A traveller stood by the roadward oath." : "A traveller renounced the roadward oath.", 8, world.Genre.CourierMinutes);
                }
                Advance(world, v, arc);
                return Director(world, v, arc, verb == "pledge" ? "The roadward oath is yours. Choose keep or break." :
                    arc.Kept ? "One intact seal now hangs from the bell." : "A broken seal joins the others beneath the bell.");
            case "perform":
                if (args is not ("party" or "nearby") || v.Speakers.FirstOrDefault(s => s.Companion) is not { } actor)
                    return Notice("Invite a nearby server companion. Choose perform party or perform nearby.");
                var publicFacts = world.Witnesses.Recall(v, actor).Where(WitnessNetwork.IsPublic);
                return new("companion", actor.Key, actor.Stance == "skeptic" ? "Count the lamps again. One has gone dark." :
                    "The old road sings beneath our feet; keep an ear on the stones.", new[] { "A short public scene without player names or private correspondence.",
                        "Speaking as " + actor.Name, WorldLens.Persona(world.Lore, actor) }.Concat(publicFacts).ToArray(), true);
            case "talk": case "scene": case "companion": case "memories":
                return Conversation(world, v, arc, verb, args);
            case "ties":
                return Notice(string.Join("\n", v.Speakers.Where(s => world.Witnesses.Nodes.ContainsKey(s.Key)).SelectMany(s =>
                    world.Witnesses.Nodes[s.Key].Links.Select(p => $"{s.Name} → {world.Witnesses.Nodes[p.Key].Name}: {p.Value.Kind} ({p.Value.Weight})")))
                    is { Length: > 0 } ties ? ties : "No couriers have introduced the local witnesses yet.");
            case "status": case "start":
                var inheritance = world.Legacies.TryGetValue(v.Family, out var legacy) ? " Family chronicle: " + legacy : string.Empty;
                return Notice(Status(world, arc) + inheritance + "\n" + Help);
            default: return Notice(Help);
        }
    }

    private static StoryTurn Conversation(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a, string verb, string words)
    {
        var npc = verb == "companion" ? v.Speakers.FirstOrDefault(s => s.Companion) : v.Speakers.FirstOrDefault(s => !s.Companion);
        if (npc is null) return Notice(verb == "companion" ? "Invite a server adventurer to your party and stand near them first." :
            "Walk up to a town witness. The fieldbook (inspect, listen, record) works anywhere.");
        var memories = w.Witnesses.Recall(v, npc);
        if (verb == "scene") memories = memories.Where(WitnessNetwork.IsPublic).ToArray();
        if (verb == "memories") return new("reflection", npc.Key, memories.Length == 0 ? "We have yet to make a memory here." : string.Join("\n", memories), memories, memories.Length > 0);
        if (a.Consulted.Count < 24) a.Consulted.Add(npc.Key);
        var partner = verb == "scene" ? v.Speakers.FirstOrDefault(s => s.Key != npc.Key) : null;
        if (verb == "scene" && partner is null) return Notice("There is no second witness within earshot.");
        Advance(w, v, a);
        var line = npc.Stance switch
        {
            "skeptic" => "A bell without a clapper? Show me what left that mark, then I may believe you.",
            "keeper" => "I keep one rubbing of every seal. Lay yours beside mine, not over it.",
            _ => "When the road vanished I tied a cord between two stones. One end is still taut.",
        };
        if (memories.Length > 0) line += " " + memories[^1];
        // Only dialogue addressed to this speaker is kept; do not give it to the scene partner.
        if (words.Length > 0) w.Witnesses.WriteLetter(v, npc, NarrativeText.Limit(words, 300));
        return new(verb == "companion" ? "companion" : "actor", npc.Key, npc.Name + ": " + line,
            new[] { "Speaking as " + npc.Name, "Stance: " + npc.Stance, WorldLens.Persona(w.Lore, npc) }.Concat(memories).ToArray(), true, partner?.Key);
    }

    private static void Advance(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a)
    {
        if (a.Chapter == 0 && (a.Evidence != 0 || a.Consulted.Count > 0 || a.EarlyBoss != null)) a.Chapter = 1;
        if (a.Chapter == 1)
        {
            var specialized = w.Genre.Route switch
            {
                "action" => a.Kills - a.BookStartKills >= w.Genre.EncounterThreshold,
                "discovery" => a.Observed.Count >= 2,
                "mystery" => a.Consulted.Count >= 2,
                _ => a.Pledged && a.Kills > a.BookStartKills,
            };
            // A complete locally witnessed dossier or earlier boss is always a valid successor, even in an empty custom map.
            if (specialized || a.Evidence == 7 || a.EarlyBoss != null) a.Chapter = 2;
        }
        if (a.Chapter == 2 && a.Accounted) a.Chapter = 3;
        if (a.Chapter == 3 && a.Observed.Contains(v.MapKey) && (a.Evidence & 4) != 0)
        {
            a.Chapter = 4;
            w.Confluences++;
            w.Legacies[v.Family] = a.Kept ? "A predecessor restored the bell." : "A predecessor silenced the bell.";
            w.Witnesses.Publish(v, w.Legacies[v.Family], 10, w.Genre.CourierMinutes);
        }
    }

    private static void Archive(WorldChronicle w, WorldChronicle.HeroArc a)
    {
        w.Archives.Add($"Edition {w.Edition}: {w.Lore} [{w.GenreName}/{w.Genre.Route}; {ActNames[a.Chapter]}]");
        if (w.Archives.Count > 12) w.Archives.RemoveAt(0);
        w.Edition++;
    }

    private static string Status(WorldChronicle w, WorldChronicle.HeroArc a)
    {
        string objective = a.Chapter switch
        {
            0 => "Inspect a marker or talk to a nearby witness.",
            1 => w.Genre.Route switch { "action" => $"Overcome {w.Genre.EncounterThreshold} foes.", "discovery" => "Inspect two distinct regions.",
                "mystery" => "Compare two witnesses.", _ => "Swear an oath and survive an encounter." } + " Alternatively: inspect, listen and record here.",
            2 => "Pledge your oath, then choose keep or break.",
            3 => "Record the decision on a marker in your current region.",
            _ => "The chapter is archived; its seal remains for your family.",
        };
        var pace = a.Respite > 0 ? "relax" : a.Pressure >= 70 ? "peak" : a.Pressure >= 40 ? "sustain" : "build";
        var profession = (a.Profession >> 4) switch { 0 => "a scholar's cipher", 1 => "a sentinel's seal", 2 => "a warden's trail", _ => "an envoy's warrant" };
        var commission = a.Assignment is { } job ? " · " + QuestBoard.Describe(job.Kind) : string.Empty;
        return $"Volume {a.Book} · Edition {w.Edition} · {ActNames[a.Chapter]} · {w.GenreName} ({w.Genre.Route}/{pace})\n{w.Lore}\n{objective}\n{profession}; {a.Seals}/3 memorial seals{commission}";
    }

    private static StoryTurn Director(WorldChronicle w, StoryView v, WorldChronicle.HeroArc a, string line, string role = "director") =>
        new(role, "director", line + "\n" + Status(w, a), [v.MapName, ActNames[a.Chapter], line], true);

    private static StoryTurn Notice(string text) => new("notice", "ledger", text, []);

    public static (string Verb, string Args) Split(string command)
    {
        var input = command.Trim();
        var at = input.IndexOf(' ');
        return at < 0 ? (input.ToLowerInvariant(), string.Empty) : (input[..at].ToLowerInvariant(), input[(at + 1)..].Trim());
    }
}
