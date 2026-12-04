// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Text.Json;

/// <summary>Stable shared prefix plus an isolated, byte-budgeted suffix. IDs, timestamps and dialogue never salt the prefix.</summary>
public sealed record PromptBook(string Prefix, string Suffix, string Hash, int Facts)
{
    private static readonly Lazy<Dictionary<string, string>> Roles = new(() =>
    {
        using var stream = typeof(PromptBook).Assembly.GetManifestResourceStream("OpenMU.Narrative.v1") ?? throw new InvalidDataException("Missing narrative prompts");
        return JsonSerializer.Deserialize<Dictionary<string, string>>(stream)!;
    });
    public static PromptBook? Build(WorldChronicle w, StoryView v, StoryTurn t, string input, int window)
    {
        if (!Roles.Value.TryGetValue(t.Role, out var role)) return null;
        // Byte upper bound plus reserve for tokenizer framing, provider overhead and up to 300 output tokens.
        var budget = Math.Min(window, 131072) - 768;
        var prefix = JsonSerializer.Serialize(new
        {
            protocol = "openmu.chronicle/1", rules = Roles.Value["global"], premise = w.Lore,
            style = w.GenreName, genre = new[] { w.Genre.Action, w.Genre.Discovery, w.Genre.Mystery, w.Genre.Survival },
            region = WorldLens.Region(w.Lore, v.MapName), roads = v.Neighbours.Distinct(StringComparer.Ordinal).Order(StringComparer.Ordinal),
        });
        var facts = t.Evidence.Take(16).Select(s => NarrativeText.Limit(s, 256)).ToList();
        var maximumInput = 640;
        while (true)
        {
            var suffix = JsonSerializer.Serialize(new { role, speaker = t.Speaker, language = v.Language,
                format = "{\"act\":\"say|ask|recall|bridge|escort|hold\",\"line\":\"in-character text\",\"facts\":[zero-based evidence indexes]}",
                optionalProposal = "Optional proposal field (commission only): survey, parley, pursue, or safeguard. Never invent ids, quantities or rewards.",
                facts, quotedPlayerOrScene = NarrativeText.Limit(input, maximumInput) });
            if (Encoding.UTF8.GetByteCount(prefix) + Encoding.UTF8.GetByteCount(suffix) <= budget)
                return new(prefix, suffix, NarrativeText.Digest(prefix), facts.Count);
            if (facts.Count > 0) { facts.RemoveAt(facts.Count - 1); continue; }
            if (maximumInput == 0) return null;
            maximumInput = Math.Max(0, maximumInput - 128);
        }
    }
}
