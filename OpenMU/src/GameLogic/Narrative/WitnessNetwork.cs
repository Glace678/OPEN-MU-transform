// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Private letters never enter the rumor graph; delivered hearsay keeps its origin, quality and time.</summary>
public sealed class WitnessNetwork
{
    private const int MaxNodes = 192, MaxEvents = 128, MaxLetters = 384, MaxContacts = 8, MaxHops = 3;
    public Dictionary<string, Node> Nodes { get; set; } = new(StringComparer.Ordinal);
    public List<Report> Reports { get; set; } = [];
    public List<Delivery> Post { get; set; } = [];
    public List<Letter> Letters { get; set; } = [];

    public void Meet(StoryView site)
    {
        foreach (var speaker in site.Speakers)
        {
            if (this.Nodes.ContainsKey(speaker.Key) || this.Nodes.Count >= MaxNodes) continue;
            var node = new Node(speaker.Name, site.MapKey, speaker.Stance, site.Neighbours);
            this.Nodes.Add(speaker.Key, node);
            foreach (var other in this.Nodes.OrderBy(p => p.Key, StringComparer.Ordinal))
            {
                if (other.Key == speaker.Key || other.Value.Links.Count >= MaxContacts || node.Links.Count >= MaxContacts) continue;
                if (other.Value.Region != site.MapKey && !site.Neighbours.Contains(other.Value.Region) && !other.Value.Roads.Contains(site.MapKey)) continue;
                var same = node.Stance == other.Value.Stance;
                var signature = NarrativeText.Digest(speaker.Key + "|" + other.Key)[0];
                string[] kinds = same ? ["ally", "kin", "mentor", "confidant"] : ["rival", "old feud", "uneasy truce", "secret pact"];
                var kind = kinds[signature % kinds.Length];
                var weight = same ? 55 : -25;
                node.Links[other.Key] = new Link(kind, weight);
                other.Value.Links[speaker.Key] = new Link(kind, weight);
                // A new contact can receive old public news, but only after the usual travel time.
                foreach (var report in this.Reports.Where(r => r.Audience.ContainsKey(other.Key)).TakeLast(4))
                    this.Schedule(report, other.Key, speaker.Key, site.Now, 2);
            }
        }
    }

    public void WriteLetter(StoryView site, StorySpeaker npc, string text, bool reply = false)
    {
        var previous = this.Letters.Where(l => l.Hero == site.Character && l.Witness == npc.Key).Take(12).ToArray();
        if (previous.Length == 12) this.Letters.Remove(previous[0]);
        this.Letters.Add(new(site.Character, npc.Key, NarrativeText.Limit(text, 300), site.Now, reply));
        if (this.Letters.Count > MaxLetters) this.Letters.RemoveAt(0);
    }

    public void Publish(StoryView site, string fact, int importance, int minutes)
    {
        var origins = site.Speakers.Where(s => this.Nodes.ContainsKey(s.Key)).ToArray();
        if (origins.Length == 0) return;
        var report = new Report(Guid.NewGuid(), site.Family, fact, importance, site.Now) { Subject = site.Character };
        this.Reports.Add(report);
        if (this.Reports.Count > MaxEvents)
        {
            var retired = this.Reports[0].Id;
            this.Reports.RemoveAt(0);
            this.Post.RemoveAll(p => p.Id == retired);
        }

        foreach (var o in origins) report.Audience[o.Key] = new Hearing(0, 100, site.Now, o.Key);
        foreach (var o in origins)
        {
            foreach (var target in this.Nodes[o.Key].Links.Keys) this.Schedule(report, o.Key, target, site.Now, minutes);
        }
    }

    public void Deliver(DateTimeOffset now, int minutes)
    {
        // Each propagation commits at a scheduled time, not login time. Cycles never resend an event.
        for (var hop = 0; hop < MaxHops; hop++)
        {
            var due = this.Post.Where(p => p.Due <= now).OrderBy(p => p.Due).ThenBy(p => p.Target, StringComparer.Ordinal).ToArray();
            if (due.Length == 0) break;
            foreach (var parcel in due)
            {
                this.Post.Remove(parcel);
                var report = this.Reports.FirstOrDefault(r => r.Id == parcel.Id);
                if (report is null || !report.Audience.TryAdd(parcel.Target, new(parcel.Hops, parcel.Quality, parcel.Due, parcel.From))) continue;
                var node = this.Nodes[parcel.Target];
                if (node.Links.TryGetValue(parcel.From, out var link))
                    node.Links[parcel.From] = link with { Weight = Math.Clamp(link.Weight + (node.Stance == "skeptic" ? -1 : 2), -100, 100) };
                foreach (var next in node.Links.Keys) this.Schedule(report, parcel.Target, next, parcel.Due, minutes);
            }
        }
    }

    public string[] Recall(StoryView site, StorySpeaker npc)
    {
        var privateLetters = this.Letters.Where(l => l.Hero == site.Character && l.Witness == npc.Key).ToList();
        var recent = privateLetters.TakeLast(4).Select(l => (l.Reply ? "Private recollection: I replied: " : "Private recollection: you said: ") + l.Text);
        var visits = privateLetters.Count(l => !l.Reply);
        var reflections = visits >= 4 ? new[] { $"Impression: I remember at least {visits} exchanges with this traveller." } : Array.Empty<string>();
        var known = this.Reports.Where(r => r.Audience.ContainsKey(npc.Key)).Select(r => (r, h: r.Audience[npc.Key]))
            .OrderByDescending(x => x.r.Importance * 8 + x.h.Quality / 4 + (x.r.Family == site.Family ? 8 : 0)
                - Math.Min(60, Math.Max(0, (site.Now - x.h.Time).TotalHours))).ThenBy(x => x.r.Id)
            .Take(6).Select(x => (x.h.Hops == 0 ? "Witnessed: " : $"Heard ({x.h.Quality}% confidence): ") + (x.r.Subject == site.Character ? "[your deed] " : x.r.Family == site.Family ? "[your household] " : "[another traveller] ") + x.r.Fact);
        return recent.Concat(reflections).Concat(known).ToArray();
    }

    public static bool IsPublic(string evidence) => evidence.StartsWith("Witnessed:", StringComparison.Ordinal) || evidence.StartsWith("Heard (", StringComparison.Ordinal);

    private void Schedule(Report report, string from, string target, DateTimeOffset now, int minutes)
    {
        var known = report.Audience[from];
        if (known.Hops >= MaxHops || report.Audience.ContainsKey(target) || this.Post.Count >= MaxEvents * MaxContacts
            || this.Post.Any(p => p.Id == report.Id && p.Target == target)) return;
        var edge = this.Nodes[from].Links[target];
        var distance = this.Nodes[from].Region == this.Nodes[target].Region ? 1 : 3;
        var quality = Math.Max(10, known.Quality - (edge.Weight >= 0 ? 12 : 25));
        this.Post.Add(new(report.Id, from, target, known.Hops + 1, quality, now.AddMinutes(minutes * distance)));
    }

    public sealed record Node(string Name, string Region, string Stance, string[] Roads)
    {
        public Dictionary<string, Link> Links { get; set; } = new(StringComparer.Ordinal);
    }
    public sealed record Link(string Kind, int Weight);
    public sealed record Letter(Guid Hero, string Witness, string Text, DateTimeOffset At, bool Reply = false);
    public sealed record Delivery(Guid Id, string From, string Target, int Hops, int Quality, DateTimeOffset Due);
    public sealed record Hearing(int Hops, int Quality, DateTimeOffset Time, string Source);
    public sealed record Report(Guid Id, string Family, string Fact, int Importance, DateTimeOffset Occurred)
    {
        public Guid? Subject { get; init; }
        public Dictionary<string, Hearing> Audience { get; set; } = new(StringComparer.Ordinal);
    }
}
