// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 管理见证传播、关系和可见的故事记忆。
// Meet、Publish、Recall、PublicFor
// StoryDirector 推进传播，StoryHost 提交私人手记。
// 公共回忆不得显示私有身份与私人对话。

namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Private letters never enter the rumor graph; delivered hearsay keeps its origin, quality and time.</summary>
public sealed partial class WitnessNetwork
{
    private const int MaxNodes = 192, MaxEvents = 128, MaxLetters = 384, MaxContacts = 8, MaxHops = 3;
    private const int MaxDigestStages = 6;
    public Dictionary<string, Node> Nodes { get; set; } = new(StringComparer.Ordinal);
    public List<Report> Reports { get; set; } = [];
    public List<Delivery> Post { get; set; } = [];
    public List<Letter> Letters { get; set; } = [];
    public Dictionary<string, List<Digest>> Digests { get; set; } = new(StringComparer.Ordinal);
    public int RosterVersion { get; set; }

    public void Seed(WorldBlueprint blueprint)
    {
        if (this.RosterVersion >= 2) return;
        this.RosterVersion = 2;
        var oldNpc = this.Nodes.Keys.ToArray();

        for (int i = 0; i < this.Letters.Count; i++)
            this.Letters[i] = this.Letters[i] with { Witness = Canonical(this.Letters[i].Witness) };
        this.MigrateDigests();
        foreach (var p in blueprint.Cast)
        {
            if (!this.Nodes.ContainsKey(p.Key) && this.Nodes.Count >= MaxNodes)
            {
                var old = this.Nodes.Last(x => x.Key != Canonical(x.Key) || !x.Key.StartsWith("npc:canon:",
                    StringComparison.Ordinal)).Key;
                this.Nodes.Remove(old);
                foreach (var node in this.Nodes.Values) node.Links.Remove(old);
                this.Post.RemoveAll(d => d.Target == old || d.From == old);
            }

            this.Nodes.TryAdd(p.Key, new(p.Name.En, p.Region + ":0", p.Stance, []));
        }

        foreach (var b in blueprint.Bonds)
        {
            var a = WorldBlueprint.KeyFor(b.From); var z = WorldBlueprint.KeyFor(b.To);
            this.Nodes[a].Links.TryAdd(z, new(b.Kind, b.Weight));
            this.Nodes[z].Links.TryAdd(a, new(b.Kind, b.Weight));
        }

        if (this.Reports.Count == 0 || oldNpc.Length == 0) return;

        List<(string OldKey, string CanonicalKey)>? migratedKeys = null;
        foreach (var k in oldNpc)
        {
            var canonical = Canonical(k);
            if (canonical != k)
            {
                migratedKeys ??= [];
                migratedKeys.Add((k, canonical));
            }
        }

        if (migratedKeys is null) return;
        foreach (var report in this.Reports)
        foreach (var (oldKey, canonicalKey) in migratedKeys)
            if (report.Audience.TryGetValue(oldKey, out var original))
                report.Audience.TryAdd(canonicalKey, original);
    }

    private static string Canonical(string key)
    {
        var parts = key.Split(':');
        return parts.Length == 7 && parts[0] == "npc" && int.TryParse(parts[3], out int id) &&
            WorldBlueprint.Classic(id) != null ? WorldBlueprint.KeyFor(id) : key;
    }

    private void MigrateDigests()
    {
        if (this.Digests.Count == 0) return;
        foreach (var oldKey in this.Digests.Keys.OrderBy(k => k, StringComparer.Ordinal).ToArray())
        {
            var slashIndex = oldKey.IndexOf('/');
            if (slashIndex <= 0) continue;
            var witnessKey = oldKey[(slashIndex + 1)..];
            var canonicalWitness = Canonical(witnessKey);
            if (canonicalWitness == witnessKey) continue;
            var targetKey = oldKey[..slashIndex] + "/" + canonicalWitness;
            this.Digests.Remove(oldKey, out var legacyStages);
            this.Digests.TryGetValue(targetKey, out var existingStages);
            this.Digests[targetKey] = MergeDigests(existingStages, legacyStages);
        }
    }

    private static List<Digest> MergeDigests(List<Digest>? existingStages, List<Digest>? legacyStages)
    {
        var merged = (existingStages ?? []).Concat(legacyStages ?? [])
            .DistinctBy(d => d.Id)
            .OrderBy(d => d.Start).ThenBy(d => d.End).ThenBy(d => d.Id)
            .ToList();
        while (merged.Count > MaxDigestStages)
        {
            var oldest = merged[0];
            var following = merged[1];
            merged.RemoveAt(1);
            var end = following.End > oldest.End ? following.End : oldest.End;
            var facts = (oldest.Facts ?? []).Take(1).Concat((following.Facts ?? []).Take(2)).ToArray();
            merged[0] = oldest with { End = end, Facts = facts };
        }

        return merged;
    }

    public void Meet(StoryView site, int minutes = 2)
    {
        foreach (var speaker in site.Speakers)
        {
            if (!this.Nodes.TryGetValue(speaker.Key, out var node))
            {
                if (this.Nodes.Count >= MaxNodes) continue;
                node = new(speaker.Name, site.MapKey, speaker.Stance, site.Neighbours);
                this.Nodes.Add(speaker.Key, node);
                foreach (var report in this.Reports.Where(r => r.Audience.Count == 0 && r.Region != null && SameRegion(
                    r.Region, site.MapKey)).TakeLast(4))
                    this.Courier(report, speaker.Key, site.Now.AddMinutes(minutes));
            }
            foreach (var other in this.Nodes.OrderBy(p => p.Key, StringComparer.Ordinal))
            {
                if (other.Key == speaker.Key || other.Value.Links.Count >= MaxContacts
                    || node.Links.Count >= MaxContacts || node.Links.ContainsKey(other.Key)) continue;
                if (!SameRegion(other.Value.Region, site.MapKey) && !site.Neighbours.Any(r => SameRegion(r,
                    other.Value.Region)) &&
                    !other.Value.Roads.Any(r => SameRegion(r, site.MapKey))) continue;
                var same = node.Stance == other.Value.Stance;
                var signature = NarrativeText.Digest(speaker.Key + "|" + other.Key)[0];
                string[] kinds = same ? ["ally", "kin", "mentor", "confidant"] : ["rival", "feud", "truce", "pact"];
                var kind = kinds[signature % kinds.Length];
                var weight = same ? 55 : -25;
                node.Links[other.Key] = new Link(kind, weight);
                other.Value.Links[speaker.Key] = new Link(kind, weight);
                // A new contact can receive old public news, but only after the usual travel time.
                foreach (var report in this.Reports.Where(r => r.Audience.ContainsKey(other.Key)).TakeLast(4))
                    this.Schedule(report, other.Key, speaker.Key, site.Now, minutes);
            }
        }
    }

    public DigestTarget? WriteLetter(StoryView site, StorySpeaker npc, string text, bool reply = false)
    {
        var old = this.Letters.Where(l => l.Hero == site.Character && l.Witness == npc.Key).ToArray();
        DigestTarget? digest = old.Length >= 12 ? this.Compact(old.Take(Math.Max(old.Length - 8, 4)).ToArray()) : null;
        if (this.Letters.Count >= MaxLetters)
        {
            var oldest = this.Letters[0];
            var extra = this.Compact(this.Letters.Where(l => l.Hero == oldest.Hero && l.Witness == oldest.Witness).Take(
                4).ToArray());
            if (extra.Hero == site.Character && extra.Witness == npc.Key) digest ??= extra;
        }

        this.Letters.Add(new(site.Character, npc.Key, NarrativeText.Limit(text, 300), site.Now, reply));
        return digest;
    }

    public bool Refine(DigestTarget d, string impression, NarrativeLocale language)
    {
        if (!this.Digests.TryGetValue(PairKey(d.Hero, d.Witness), out var history)) return false;
        var i = history.FindIndex(x => x.Id == d.Id);
        if (i < 0) return false;
        history[i] = history[i] with { Impression = NarrativeText.Limit(impression, 240), Language = language.Code };
        return true;
    }

    private DigestTarget Compact(Letter[] letters)
    {
        var first = letters[0];
        foreach (var letter in letters) this.Letters.Remove(letter);
        var facts = letters.Where(x => !x.Reply).DefaultIfEmpty(first)
            .OrderByDescending(x => Salient().IsMatch(x.Text)).ThenBy(x => x.At)
            .Select(x => NarrativeText.Limit(x.Text, 180)).Distinct(StringComparer.Ordinal).Take(3).ToArray();
        var key = PairKey(first.Hero, first.Witness);
        if (!this.Digests.TryGetValue(key, out var stages))
        {
            if (this.Digests.Count >= 384) this.Digests.Remove(this.Digests.MinBy(x => x.Value[^1].End).Key);
            this.Digests[key] = stages = [];
        }

        if (stages.Count == 6)
        {
            var oldest = stages[0]; var following = stages[1];
            stages.RemoveAt(1);
            stages[0] = oldest with { End = following.End, Facts = oldest.Facts.Take(1).Concat(following.Facts.Take(2))
                .ToArray() };
        }

        var stage = new Digest(Guid.NewGuid(), first.At, letters[^1].At, facts);
        stages.Add(stage);
        return new(first.Hero, first.Witness, stage.Id, facts);
    }

    [System.Text.RegularExpressions.GeneratedRegex("promise|swear|bring|remember|name|meet|oath|约|約|誓|带|記住|记住|名字|见面|明天",
        System.Text.RegularExpressions.RegexOptions.IgnoreCase
            | System.Text.RegularExpressions.RegexOptions.CultureInvariant)]
    private static partial System.Text.RegularExpressions.Regex Salient();

    private static string PairKey(Guid hero, string witness) => hero.ToString("N") + "/" + witness;
    private static bool SameRegion(string a, string b) => a == b ||
        WorldBlueprint.MapId(a) is var i && i >= 0 && i == WorldBlueprint.MapId(b) &&
        (a.EndsWith(":0", StringComparison.Ordinal) || b.EndsWith(":0", StringComparison.Ordinal));

    public void Publish(StoryView site, string fact, int importance, int minutes) =>
        this.Publish(site, fact, importance, minutes, null, null);

    public void Publish(StoryView site, string fact, int importance, int minutes, string? kind, int? monster)
    {
        var origins = site.Speakers.Where(s => this.Nodes.ContainsKey(s.Key)).ToArray();
        var report = new Report(Guid.NewGuid(), site.Family, fact, importance, site.Now)
        {
            Subject = site.Character, Region = site.MapKey, Kind = kind, Monster = monster, Language = site.Locale.Code,
        };
        this.Add(report);
        foreach (var o in origins) report.Audience[o.Key] = new Hearing(0, 100, site.Now, o.Key);
        foreach (var o in origins)
        foreach (var target in this.Nodes[o.Key].Links.Keys)
            this.Schedule(report, o.Key, target, site.Now, minutes);
        if (origins.Length == 0)
        foreach (var n in this.Nodes.Where(n => SameRegion(n.Value.Region, site.MapKey)).Take(3))
            this.Courier(report, n.Key, site.Now.AddMinutes(minutes));
    }

    public void PublishSeeds(StoryView site, BlueprintPatch patch, int edition, int minutes)
    {
        foreach (var seed in patch.Rumors)
        {
            var report = new Report(Guid.NewGuid(), "", seed.Line, 6, site.Now) { Region = seed.Region + ":0", Kind =
                "seed", Language = patch.Locale, Edition = edition };
            this.Add(report);
            foreach (var n in this.Nodes.Where(n => SameRegion(n.Value.Region, report.Region)).Take(3))
                this.Courier(report, n.Key, site.Now.AddMinutes(minutes));
        }
    }

    public void RetireSeeds(int edition)
    {
        var old = this.Reports.Where(r => r.Edition > 0 && r.Edition < edition).Select(r => r.Id).ToHashSet();
        this.Reports.RemoveAll(r => old.Contains(r.Id));
        this.Post.RemoveAll(r => old.Contains(r.Id));
    }

    private void Courier(Report report, string key, DateTimeOffset at)
    {
        if (!report.Audience.ContainsKey(key) && this.Post.Count < MaxEvents * MaxContacts && !this.Post.Any(p
            => p.Id == report.Id && p.Target == key))
            this.Post.Add(new(report.Id, "courier", key, 1, 72, at));
    }

    private void Add(Report report)
    {
        this.Reports.Add(report);
        if (this.Reports.Count > MaxEvents)
        {
            var retired = this.Reports[0].Id;
            this.Reports.RemoveAt(0);
            this.Post.RemoveAll(p => p.Id == retired);
        }

    }

    public void Deliver(DateTimeOffset now, int minutes)
    {
        // Each propagation commits at a scheduled time, not login time. Cycles never resend an event.
        for (var hop = 0; hop < MaxHops; hop++)
        {
            var due = this.Post.Where(p => p.Due <= now).OrderBy(p => p.Due).ThenBy(p => p.Target,
                StringComparer.Ordinal).ToArray();
            if (due.Length == 0) break;
            foreach (var parcel in due)
            {
                this.Post.Remove(parcel);
                var report = this.Reports.FirstOrDefault(r => r.Id == parcel.Id);
                if (report is null || !this.Nodes.TryGetValue(parcel.Target, out var node) ||
                    !report.Audience.TryAdd(parcel.Target, new(parcel.Hops, parcel.Quality, parcel.Due,
                        parcel.From))) continue;
                if (node.Links.TryGetValue(parcel.From, out var link))
                    node.Links[parcel.From] = link with { Weight = Math.Clamp(link.Weight + (node.Stance == "skeptic"
                        ? -1 : 2), -100, 100) };
                foreach (var next in node.Links.Keys) this.Schedule(report, parcel.Target, next, parcel.Due, minutes);
            }
        }
    }

    public string[] Recall(StoryView site, StorySpeaker npc)
    {
        var l = site.Locale;
        var recent = this.Letters.Where(x => x.Hero == site.Character && x.Witness == npc.Key).TakeLast(4)
            .Select(x => l.Text(x.Reply ? "memory.reply" : "memory.you", x.Text));
        IEnumerable<string> old = [];
        if (this.Digests.TryGetValue(PairKey(site.Character, npc.Key), out var history))
            old = history.Take(1).Concat(history.TakeLast(2)).DistinctBy(x => x.Id).Select(x =>
                l.Text("memory.digest", x.Impression != null && x.Language == l.Code
                    ? x.Impression + " · " + x.Facts[0] : l.Text("memory.summary", string.Join(" · ", x.Facts))));
        return recent.Concat(old).Concat(this.PublicFor(site, npc)).ToArray();
    }

    public string[] PublicFor(StoryView site, StorySpeaker npc, bool shareable = false)
    {
        var l = site.Locale;
        return this.Reports.Where(r => r.Audience.TryGetValue(npc.Key, out var h) && h.Time <= site.Now)
            .Select(r => (r, h: r.Audience[npc.Key])).OrderByDescending(x => x.r.Importance * 8 + x.h.Quality / 4 +
                (!shareable && x.r.Family == site.Family ? 8 : 0) - Math.Min(60, Math.Max(0,
                    (site.Now - x.h.Time).TotalHours)))
            .ThenBy(x => x.r.Id).Take(6).Select(x =>
            {
                string subjectKey;
                if (x.r.Subject is null)
                {
                    subjectKey = "memory.world";
                }
                else if (shareable)
                {
                    subjectKey = "memory.other";
                }
                else if (x.r.Subject == site.Character)
                {
                    subjectKey = "memory.your";
                }
                else
                {
                    subjectKey = x.r.Family == site.Family ? "memory.house" : "memory.other";
                }

                var subject = l.Text(subjectKey);
                var fact = x.r.Kind switch
                {
                    "victory" or "fall" or "clash" or "revenge" => l.Text("event." + x.r.Kind, ThreatRegistry.Epithet(
                        x.r.Monster ?? 0, x.r.Region ?? "",l)),
                    "oathKept" or "oathBroken" => l.Text("event." + x.r.Kind),
                    "relic" => x.r.Language == l.Code ? l.Text("event.relic", x.r.Fact) : l.Text(
                        "event.relicAnonymous"),
                    "seed" => x.r.Language == l.Code ? x.r.Fact : l.Text("memory.old"),
                    _ => l.Chinese && !l.FitsSpeech(x.r.Fact) ? l.Text("memory.old") : x.r.Fact,
                };
                return x.h.Hops == 0 ? l.Text("memory.seen", subject, fact) : l.Text("memory.heard", x.h.Quality,
                    subject, fact);
            }).ToArray();
    }

    private void Schedule(Report report, string from, string target, DateTimeOffset now, int minutes)
    {
        var known = report.Audience[from];
        if (known.Hops >= MaxHops || report.Audience.ContainsKey(target) || this.Post.Count >= MaxEvents * MaxContacts
            || this.Post.Any(p => p.Id == report.Id && p.Target == target)) return;
        var edge = this.Nodes[from].Links[target];
        var distance = SameRegion(this.Nodes[from].Region, this.Nodes[target].Region) ? 1 : 3;
        var quality = Math.Max(10, known.Quality - (edge.Weight >= 0 ? 12 : 25));
        this.Post.Add(new(report.Id, from, target, known.Hops + 1, quality, now.AddMinutes(minutes * distance)));
    }

    public sealed record Node(string Name, string Region, string Stance, string[] Roads)
    {
        public Dictionary<string, Link> Links { get; set; } = new(StringComparer.Ordinal);
    }
    public sealed record Link(string Kind, int Weight);
    public sealed record Letter(Guid Hero, string Witness, string Text, DateTimeOffset At, bool Reply = false);
    public sealed record Digest(Guid Id, DateTimeOffset Start, DateTimeOffset End, string[] Facts, string? Impression =
        null, string? Language = null);
    public sealed record DigestTarget(Guid Hero, string Witness, Guid Id, string[] Quotes);
    public sealed record Delivery(Guid Id, string From, string Target, int Hops, int Quality, DateTimeOffset Due);
    public sealed record Hearing(int Hops, int Quality, DateTimeOffset Time, string Source);
    public sealed record Report(Guid Id, string Family, string Fact, int Importance, DateTimeOffset Occurred)
    {
        public Guid? Subject { get; init; }
        public string? Region { get; init; }
        public string? Kind { get; init; }
        public int? Monster { get; init; }
        public string? Language { get; init; }
        public int Edition { get; init; }
        public Dictionary<string, Hearing> Audience { get; set; } = new(StringComparer.Ordinal);
    }
}
