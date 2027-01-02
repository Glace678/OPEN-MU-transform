// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 将模型提出的世界蓝图补丁解析为受限结构。
// Parse
// 由 ModelCluster 接收，StoryHost 才能提交。
// 校验地图、篇章和 UTF-8 预算，拒绝非法生成。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Text.Json;

/// <summary>Prose only, decoded fail-closed against the authoritative atlas and the requested locale.</summary>
public sealed record BlueprintPatch(string Locale, string Faction, BlueprintPatch.ActPatch[] Acts,
    BlueprintPatch.RegionPatch[] Regions, BlueprintPatch.RumorPatch[] Rumors)
{
    public sealed record ActPatch(int Index, string Title, string Conflict);
    public sealed record RegionPatch(int Id, string Landmark, string Faction, string Crisis);
    public sealed record RumorPatch(int Region, string Line);

    public static BlueprintPatch? Parse(string raw, WorldBlueprint bible, NarrativeLocale language)
    {
        if (SpeechEnvelope.Unwrap(raw) is not { } json) return null;
        try
        {
            using var doc = JsonDocument.Parse(json, new() { AllowTrailingCommas = true, MaxDepth = 8 });
            var r = doc.RootElement;
            Fields(r, "faction", "acts", "regions", "rumors");
            var faction = Line(r, "faction", 54, language);
            var acts = Elements(r, "acts", 4, 4).Select(x =>
            {
                Fields(x, "index", "title", "conflict");
                return new ActPatch(x.GetProperty("index").GetInt32(), Line(x, "title", 64, language), Line(x,
                    "conflict", 132, language));
            }).OrderBy(x => x.Index).ToArray();
            if (!acts.Select(x => x.Index).SequenceEqual(new[] { 0, 1, 2, 3 })) return null;
            var maps = bible.Regions.Select(x => x.Id).ToHashSet();
            var regions = Elements(r, "regions", 1, Math.Max(3, bible.Regions.Length)).Select(x =>
            {
                Fields(x, "id", "landmark", "faction", "crisis");
                return new RegionPatch(x.GetProperty("id").GetInt32(), Line(x, "landmark", 64, language), Line(x,
                    "faction", 54, language), Line(x, "crisis", 132, language));
            }).OrderBy(x => x.Id).ToArray();
            if (regions.Any(x => !maps.Contains(x.Id)) || regions.Select(x => x.Id).Distinct().Count(
                ) != regions.Length) return null;
            var rumors = Elements(r, "rumors", 2, 6).Select(x =>
            {
                Fields(x, "region", "line");
                return new RumorPatch(x.GetProperty("region").GetInt32(), Line(x, "line", 132, language));
            }).OrderBy(x => x.Region).ThenBy(x => x.Line, StringComparer.Ordinal).ToArray();
            return rumors.All(x => maps.Contains(x.Region)) && rumors.Distinct().Count() == rumors.Length
                ? new(language.Code, faction, acts, regions, rumors) : null;
        }
        catch (Exception ex) when (ex is JsonException or FormatException or InvalidOperationException
            or ArgumentException) { return null; }
    }

    private static void Fields(JsonElement value, params ReadOnlySpan<string> exact)
    {
        if (value.ValueKind != JsonValueKind.Object)
        {
            throw new FormatException();
        }

        int seen = 0;
        int count = 0;
        foreach (var prop in value.EnumerateObject())
        {
            int index = -1;
            for (int i = 0; i < exact.Length; i++)
            {
                if (prop.NameEquals(exact[i]))
                {
                    index = i;
                    break;
                }
            }

            if (index < 0 || (seen & (1 << index)) != 0)
            {
                throw new FormatException();
            }

            seen |= 1 << index;
            count++;
        }

        if (count != exact.Length)
        {
            throw new FormatException();
        }
    }

    private static JsonElement.ArrayEnumerator Elements(JsonElement value, string key, int min, int max)
    {
        var arr = value.GetProperty(key);
        if (arr.ValueKind != JsonValueKind.Array || arr.GetArrayLength() < min || arr.GetArrayLength(
            ) > max) throw new FormatException();
        return arr.EnumerateArray();
    }

    private static string Line(JsonElement v, string key, int bytes, NarrativeLocale locale)
    {
        var line = v.GetProperty(key).GetString()?.Trim();
        if (string.IsNullOrEmpty(line) || Encoding.UTF8.GetByteCount(line) > bytes || line.Contains('<') || line.Any(
            char.IsControl) || !locale.FitsSpeech(line))
            throw new FormatException();
        return line;
    }
}
