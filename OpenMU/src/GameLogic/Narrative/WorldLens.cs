// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Interpret an existing place and its cast under a new premise; never replace map or monster IDs.</summary>
public static class WorldLens
{
    public static string Region(string lore, string map)
    {
        var (place, faction, _) = Imagery(lore);
        return map + ", " + place + " of the " + faction;
    }

    public static string Persona(string lore, StorySpeaker s)
    {
        var (_, faction, material) = Imagery(lore);
        return s.Stance switch
        {
            "skeptic" => $"A former assessor for the {faction}. Speaks in short questions; lost a sibling to a forged {material} seal. Wants a second witness.",
            "keeper" => $"A keeper of the {faction}'s register. Speaks precisely, values oaths, and quietly wants a missing apprentice found.",
            _ => $"A surveyor expelled by the {faction}. Speaks through landmarks and wants the last safe route kept open.",
        };
    }

    private static (string, string, string) Imagery(string lore)
    {
        var text = lore.ToLowerInvariant();
        if (new[] { "steam", "clock", "蒸汽", "机械" }.Any(text.Contains)) return ("last boilerhouse", "Copper Choir", "copper");
        if (new[] { "deep", "sea", "tide", "深海", "潮汐" }.Any(text.Contains)) return ("drowned observatory", "Ninth Tide", "coral");
        if (new[] { "star", "astral", "星", "虚空" }.Any(text.Contains)) return ("orbital beacon", "Broken Meridian", "glass");
        if (new[] { "god", "ragnar", "诸神", "神" }.Any(text.Contains)) return ("fallen altar", "Last Witnesses", "ash");
        return ("waystation", "Bellwardens", "wax");
    }
}
