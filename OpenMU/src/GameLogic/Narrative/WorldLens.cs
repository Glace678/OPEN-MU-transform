// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Read-only view of the authored atlas and personas.</summary>
public static class WorldLens
{
    public static string Region(string lore, string map) => WorldBlueprint.Create(lore, GenreProfile.Adventure).Region(-1, map, NarrativeLocale.For("en")).Landmark;
    public static string Name(WorldBlueprint b, StorySpeaker s, NarrativeLocale l) => b.Find(s)?.Name.In(l) ?? s.Name;

    public static string Persona(WorldBlueprint b, StorySpeaker s, NarrativeLocale l)
    {
        if (b.Find(s) is { } p) return string.Join(" · ", p.Profession.In(l), p.Voice.In(l), p.Desire.In(l));
        return b.Authority.In(l) + " · " + l.Text("npc." + Stance(s));
    }

    public static string Greeting(WorldBlueprint b, StorySpeaker s, NarrativeLocale l) => b.Find(s)?.Greeting.In(l) ?? l.Text("npc." + Stance(s));
    private static string Stance(StorySpeaker s) => s.Stance is "keeper" or "skeptic" ? s.Stance : "pathfinder";
}
