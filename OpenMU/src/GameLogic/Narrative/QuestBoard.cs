// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>A model can propose one objective from this alphabet. Only an explicit accept and authoritative evidence can settle it.</summary>
public static class QuestBoard
{
    public static bool Known(string? job) => job is "survey" or "parley" or "pursue" or "safeguard";
    public static string Select(GenreProfile genre) => genre.Route switch
    { "action" => "pursue", "mystery" => "parley", "survival" => "safeguard", _ => "survey" };

    public static StoryTurn Accept(WorldChronicle w, WorldChronicle.HeroArc a, StoryView v)
    {
        if (a.Assignment is { } existing) return Note("Already accepted: " + Describe(existing.Kind));
        var choice = Known(a.Offer) ? a.Offer! : Select(w.Genre);
        a.Assignment = new(choice, v.MapKey, a.Kills, w.Genre.EncounterThreshold, 0);
        a.Offer = null;
        return Note("Commission accepted. " + Describe(choice) + " A local dossier (inspect, listen, record) also satisfies the commission.");
    }

    public static void Observe(WorldChronicle.HeroArc a, StoryView v, string verb)
    {
        if (a.Assignment is not { } job) return;
        int dossier = job.Dossier | (verb switch { "inspect" => 1, "listen" => 2, "record" => 4, _ => 0 });
        bool done = dossier == 7 || job.Kind switch
        {
            "survey" => verb == "inspect" && v.MapKey != job.Anchor,
            "parley" => verb == "talk" && v.Speakers.Any(s => !s.Companion),
            "pursue" => a.Kills - job.StartKills >= job.Required,
            "safeguard" => verb == "keep" && a.Pledged,
            _ => false,
        };
        if (!done) { a.Assignment = job with { Dossier = dossier }; return; }
        a.Assignment = null;
        a.Seals = Math.Min(3, a.Seals + 1);
        a.LastCommission = job.Kind;
    }

    public static string Describe(string kind) => kind switch
    {
        "survey" => "Inspect a different region.", "parley" => "Speak with a witness at close range.",
        "pursue" => "Overcome local foes.", _ => "Keep an oath you have sworn.",
    };

    private static StoryTurn Note(string t) => new("notice", "ledger", t, []);
    public sealed record Job(string Kind, string Anchor, int StartKills, int Required, int Dossier);
}
