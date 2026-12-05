// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 发放、受理与结算叙事委托。
// Select、Accept、Observe
// StoryDirector 提交已观察的游戏事实。
// 模型只能建议，不可跳过委托前置条件。

namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Constrained, genre-scored objectives. Every branch has a local three-evidence alternative and pays no game assets.</summary>
public static class QuestBoard
{
    public static bool Known(string? k)
        => k is "survey" or "parley" or "pursue" or "safeguard" or "patrol" or "revenge" or "omen" or "cordon";

    public static string Select(WorldChronicle w, WorldChronicle.HeroArc a, StoryView v)
    {
        var g = w.Genre;
        (string Kind, int Score)[] ranks =
        [
            ("pursue", g.Action + (a.Pressure >= 45 ? 10 : 0)), ("survey", g.Discovery + (v.Neighbours.Length > 0 ? 15
                : 0)),
            ("parley", g.Mystery + (v.Speakers.Count(s => !s.Companion) >= 2 ? 18 : -8)), ("safeguard",
                g.Survival + (a.Pledged ? 16 : 0)),
            ("patrol", (g.Discovery + g.Action + g.Survival) / 3 + (v.Speakers.Any(s => s.Companion) ? 35 : -90)),
            ("revenge", a.Nemeses.Values.Any(n => !n.Avenged) ? 130 : -100),
            ("omen", (g.Discovery + g.Mystery) / 2 + (a.Chapter >= 1 ? 18 : 0)), ("cordon",
                (g.Action + g.Survival) / 2 + (a.Pressure >= 40 ? 24 : 0)),
        ];
        return ranks.OrderByDescending(o => o.Score - (a.LastCommission == o.Kind ? 24 : 0))
            .ThenBy(o => NarrativeText.Digest(v.Character.ToString(
                "N") + "/" + a.Book + "/" + w.Edition + "/" + o.Kind), StringComparer.Ordinal).First().Kind;
    }

    public static bool CanOffer(string? kind, WorldChronicle.HeroArc a, StoryView v) => Known(kind) && (kind switch
    {
        "revenge" => a.Nemeses.Values.Any(n => !n.Avenged), "patrol" => v.Speakers.Any(s => s.Companion), _ => true,
    });

    public static StoryTurn Accept(WorldChronicle w, WorldChronicle.HeroArc a, StoryView v)
    {
        var l = v.Locale;
        if (a.Assignment is { } active) return Note(l.Text("quest.already", Describe(active.Kind, l)));
        if (!Known(a.Offer)) return Note(l.Text("quest.noOffer"));
        var choice = CanOffer(a.Offer, a, v) ? a.Offer! : Select(w, a, v);
        var target = choice == "revenge" ? a.Nemeses.Values.Where(n => !n.Avenged).OrderByDescending(n => n.Rebuffs)
            .ThenByDescending(n => n.Last).FirstOrDefault()?.Monster : null;
        a.Assignment = new(choice, v.MapKey, a.Kills, w.Genre.EncounterThreshold, 0, target);
        a.Offer = null; a.OfferKey = default;
        return Note(l.Text("quest.accept", Describe(choice, l)));
    }

    public static bool Observe(WorldChronicle.HeroArc a, StoryView v, string verb)
    {
        if (a.Assignment is not { } job) return false;
        int dossier = job.Dossier | (verb switch { "inspect" => 1, "listen" => 2, "record" => 4, _ => 0 });
        var first = job.Witness; var stance = job.Stance;
        bool compared = false;
        if (job.Kind == "parley" && verb is "talk" or "scene" && v.Speakers.FirstOrDefault(s
            => !s.Companion) is { } who)
        {
            if (first == null) { first = who.Key; stance = who.Stance; }
            compared = v.Speakers.Where(s => !s.Companion).Take(verb == "scene" ? 2 : 1).Any(s => s.Key != first
                && s.Stance != stance);
        }

        bool done = dossier == 7 || (job.Kind switch
        {
            "survey" => verb == "inspect" && v.MapKey != job.Anchor, "parley" => compared, "pursue"
                => a.Kills - job.StartKills >= job.Required,
            "safeguard" => verb == "keep" && a.Pledged && v.MapKey != job.Anchor,
            "patrol" => verb == "record" && (dossier & 1) != 0 && v.Speakers.Any(s => s.Companion),
            "revenge" => job.Target is { } target && a.Nemeses.TryGetValue(target, out var n) && n.Avenged,
            "omen" => verb == "record" && (dossier & 3) == 3, "cordon" => verb == "listen" && a.Kills > job.StartKills,
                _ => false,
        });
        if (!done) { a.Assignment = job with { Dossier = dossier, Witness = first, Stance = stance }; return false; }
        a.Assignment = null;
        a.Seals = Math.Min(3, a.Seals + 1);
        a.LastCommission = job.Kind;
        return true;
    }

    public static string Describe(string kind, NarrativeLocale? locale = null) => (locale ?? NarrativeLocale.For(
        "en")).Text("quest." + (Known(kind) ? kind : "survey"));
    private static StoryTurn Note(string t) => new("notice","ledger",t,[]);
    public sealed record Job(string Kind, string Anchor, int StartKills, int Required, int Dossier, int? Target = null,
        string? Witness = null, string? Stance = null);
}
