// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 解析结构化叙事输出为受限对白。
// Parse
// ModelCluster 校验事实范围与私人同伴模式。
// 不接受越界事实引用，也不为模型授予玩法权限。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Text.Json;

/// <summary>Strict, non-executable model intent. Only a balanced leading think block and a JSON markdown fence may be unwrapped.</summary>
public sealed record SpeechEnvelope(string Act, string Line, int[] Facts, string? Proposal = null)
{
    public static SpeechEnvelope? Parse(string raw, int factCount, bool companion)
    {
        if (Unwrap(raw) is not { } s) return null;
        try
        {
            using var doc = JsonDocument.Parse(s, new() { AllowTrailingCommas = true, MaxDepth = 6 });
            var r = doc.RootElement;
            if (r.ValueKind != JsonValueKind.Object) return null;
            JsonElement actElement = default, lineElement = default, factsElement = default, proposalElement = default;
            bool hasAct = false, hasLine = false, hasFacts = false, hasProposal = false;
            foreach (var prop in r.EnumerateObject())
            {
                switch (prop.Name)
                {
                    case "act":
                        if (hasAct) return null;
                        hasAct = true;
                        actElement = prop.Value;
                        break;
                    case "line":
                        if (hasLine) return null;
                        hasLine = true;
                        lineElement = prop.Value;
                        break;
                    case "facts":
                        if (hasFacts) return null;
                        hasFacts = true;
                        factsElement = prop.Value;
                        break;
                    case "proposal":
                        if (hasProposal) return null;
                        hasProposal = true;
                        proposalElement = prop.Value;
                        break;
                    default:
                        return null;
                }
            }

            if (!hasAct || actElement.ValueKind != JsonValueKind.String
                || !hasLine || lineElement.ValueKind != JsonValueKind.String
                || !hasFacts || factsElement.ValueKind != JsonValueKind.Array
                || factsElement.GetArrayLength() > 8)
            {
                return null;
            }

            var act = actElement.GetString()!;
            if (act is not ("say" or "ask" or "recall" or "bridge") && !(companion
                && act is ("escort" or "hold"))) return null;
            var line = lineElement.GetString()!.Trim();
            if (line.Length is < 1 or > 480 || line.Contains('<') || line.Any(char.IsControl)) return null;
            var facts = new HashSet<int>();
            foreach (var item in factsElement.EnumerateArray())
                if (item.ValueKind != JsonValueKind.Number || !item.TryGetInt32(out int id) || id < 0 || id >= factCount
                    || !facts.Add(id)) return null;
            string? proposal = null;
            if (hasProposal && proposalElement.ValueKind != JsonValueKind.Null)
            {
                if (proposalElement.ValueKind != JsonValueKind.String) return null;
                var candidate = proposalElement.GetString();
                if (!QuestBoard.Known(candidate)) return null;
                proposal = candidate;
            }

            return new(act, line, facts.Order().ToArray(), proposal);
        }
        catch (Exception ex) when (ex is JsonException or InvalidOperationException
            or ArgumentException) { return null; }
    }

    internal static string? Unwrap(string raw)
    {
        if (raw.Length > 12000) return null;
        var s = raw.Trim();
        if (s.StartsWith("<think>", StringComparison.OrdinalIgnoreCase))
        {
            var end = s.IndexOf("</think>", StringComparison.OrdinalIgnoreCase);
            if (end < 0) return null;
            s = s[(end + 8)..].TrimStart();
        }
        if (s.StartsWith("```", StringComparison.Ordinal) && s.EndsWith("```", StringComparison.Ordinal))
        {
            var nl = s.IndexOf('\n');
            if (nl < 3) return null;
            var header = s[..nl].Trim();
            if (!header.Equals("```", StringComparison.Ordinal)
                && !header.Equals("```json", StringComparison.OrdinalIgnoreCase)) return null;
            s = s[(nl + 1)..^3].Trim();
        }

        return s;
    }
}
