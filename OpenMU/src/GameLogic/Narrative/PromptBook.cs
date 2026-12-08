// <copyright file="PromptBook.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 组装模型共享静态前缀与当前世界线/角色请求动态后缀。
// Build、VerifyPrefixHash
// 接受世界快照和回合事实，交给 ProviderTransport。
// 支持向后兼容的 auto/compact/extended 档与动静态严格分离的 static 缓存门槛档。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Text.Encodings.Web;
using System.Text.Json;

/// <summary>
/// Suffix visibility is separate from the shared writing reference. In <c>static</c> tier, <see cref="Prefix"/>
/// is worldline-invariant while active worldline state travels inside <see cref="Suffix"/>.
/// </summary>
/// <param name="Prefix">System/cached prefix text.</param>
/// <param name="Suffix">Turn-scoped (and in static mode, worldline-scoped) user payload.</param>
/// <param name="Hash">Uppercase SHA-256 digest of <paramref name="Prefix"/>.</param>
/// <param name="Facts">Number of verified evidence items retained in <paramref name="Suffix"/>.</param>
/// <param name="MaxOutput">Maximum output token budget reserved for generation.</param>
/// <param name="Tier">Resolved prefix tier (<c>compact</c>, <c>long</c>, <c>extended</c>, or <c>static</c>).</param>
public sealed record PromptBook(
    string Prefix,
    string Suffix,
    string Hash,
    int Facts,
    int MaxOutput = 300,
    string Tier = "compact")
{
    private const string BlueprintFormat =
        "{\"faction\":string,\"acts\":[{\"index\":0..3,\"title\":string,\"conflict\":string}],"
        + "\"regions\":[{\"id\":map,\"landmark\":string,\"faction\":string,\"crisis\":string}],"
        + "\"rumors\":[{\"region\":map,\"line\":string}]} Four distinct acts; 1–3 regions and 2–3 rumors. "
        + "Max UTF-8 bytes: faction 54, title or landmark 64, conflict/crisis/line 132.";

    private const string SpeechFormat =
        "{\"act\":\"say|ask|recall|bridge|escort|hold\",\"line\":\"character speech\","
        + "\"facts\":[0],\"proposal\":\"optional for commission\"}";

    private static readonly JsonSerializerOptions Json = new()
    {
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    private static readonly Lazy<Manual> Rules = new(LoadManual);

    /// <summary>Gets the exact UTF-8 byte length of <see cref="Prefix"/>.</summary>
    public int PrefixBytes => Encoding.UTF8.GetByteCount(this.Prefix);

    /// <summary>Gets the exact UTF-8 byte length of <see cref="Suffix"/>.</summary>
    public int SuffixBytes => Encoding.UTF8.GetByteCount(this.Suffix);

    /// <summary>Gets the conservative local token floor estimate of <see cref="Prefix"/>.</summary>
    public int EstimatedPrefixTokens => NarrativePrefixPolicy.EstimateTokenFloor(this.Prefix);

    /// <summary>Gets a value indicating whether <see cref="Prefix"/> is isolated from worldline state.</summary>
    public bool IsStaticPrefix => string.Equals(this.Tier, "static", StringComparison.Ordinal);

    /// <summary>Assembles a bounded prompt prefix and suffix for the given worldline and cache policy.</summary>
    /// <param name="w">Current world chronicle snapshot.</param>
    /// <param name="v">Authorized player scene view.</param>
    /// <param name="t">Selected narrative turn.</param>
    /// <param name="input">Quoted player or prior public line.</param>
    /// <param name="window">Route context window in tokens.</param>
    /// <param name="profile">Profile (<c>auto</c>, <c>compact</c>, <c>extended</c>, or <c>static</c>).</param>
    /// <param name="minPrefixTokens">Optional minimum prefix token threshold for cache eligibility.</param>
    /// <returns>A bounded <see cref="PromptBook"/>, or <c>null</c> if the window cannot fit the turn.</returns>
    public static PromptBook? Build(
        WorldChronicle w,
        StoryView v,
        StoryTurn t,
        string input,
        int window,
        string profile = "auto",
        int minPrefixTokens = 0)
    {
        var manual = Rules.Value;
        var blueprint = w.EnsureBlueprint();
        if (!manual.Roles.TryGetValue(t.Role, out var role))
        {
            return null;
        }

        var maxOutput = ResolveMaxOutput(t);
        var tier = ResolveTier(window, profile, minPrefixTokens);
        var selection = SelectPrefix(w, blueprint, manual, window, maxOutput, profile, minPrefixTokens, tier);
        if (selection is null)
        {
            return null;
        }

        return FitSuffix(w, blueprint, v, t, role, input, window, maxOutput, selection.Value);
    }

    /// <summary>Verifies that <see cref="Hash"/> matches the live UTF-8 bytes of <see cref="Prefix"/>.</summary>
    /// <returns><c>true</c> when the prefix SHA-256 digest is intact; otherwise, <c>false</c>.</returns>
    public bool VerifyPrefixHash() => NarrativePrefixPolicy.VerifyDigest(this.Prefix, this.Hash);

    private static int ResolveMaxOutput(StoryTurn turn)
    {
        if (turn.MakeBlueprint)
        {
            return 1050;
        }

        return turn.Role == "reflection" ? 160 : 300;
    }

    private static string ResolveTier(int window, string profile, int minPrefixTokens)
    {
        if (profile == "compact")
        {
            return "compact";
        }

        if (profile == "static" || (profile != "extended" && minPrefixTokens > 1150))
        {
            return "static";
        }

        if (window < 8192)
        {
            return "compact";
        }

        return window >= 32768 && profile == "extended" ? "extended" : "long";
    }

    private static PrefixSelection? SelectPrefix(
        WorldChronicle world,
        WorldBlueprint blueprint,
        Manual manual,
        int window,
        int maxOutput,
        string profile,
        int minPrefixTokens,
        string tier)
    {
        var tokenBudget = Math.Min(window, 131072) - maxOutput - 530;
        if (tier == "static")
        {
            var targetFloor = Math.Max(NarrativePrefixPolicy.DefaultCacheThresholdTokens, minPrefixTokens);
            var artifact = NarrativePrefixPolicy.BuildStatic(targetFloor);
            var remaining = tokenBudget - artifact.EstimatedMaxTokens;
            if (remaining >= 512)
            {
                return new PrefixSelection("static", artifact.Prefix, artifact.Hash, remaining);
            }

            if (profile == "static" || window < 8192)
            {
                return null;
            }

            tier = "long";
        }

        var prefix = PrefixFor(world, blueprint, manual, tier);
        var suffixBudget = tokenBudget - Encoding.UTF8.GetByteCount(prefix);
        return suffixBudget > 0
            ? new PrefixSelection(tier, prefix, NarrativeText.Digest(prefix), suffixBudget)
            : null;
    }

    private static PromptBook? FitSuffix(
        WorldChronicle world,
        WorldBlueprint blueprint,
        StoryView view,
        StoryTurn turn,
        string role,
        string input,
        int window,
        int maxOutput,
        PrefixSelection selected)
    {
        var facts = turn.Evidence.Take(16).Select(s => NarrativeText.Limit(s, 240)).ToList();
        var limit = turn.MakeBlueprint ? 610 : 560;
        var localInfo = blueprint.Region(WorldBlueprint.MapId(view.MapKey), view.MapName, view.Locale);
        var local = NarrativeText.Limit(
            localInfo.Name + " / " + localInfo.Landmark + " / " + localInfo.Faction,
            204);
        var format = turn.MakeBlueprint ? BlueprintFormat : SpeechFormat;
        var worldline = selected.Tier == "static" ? BuildDynamicWorldline(world, blueprint) : null;

        while (true)
        {
            var suffix = SerializeSuffix(
                blueprint, view, turn, role, format, local, facts, input, limit, worldline);
            var suffixCost = selected.Tier == "static"
                ? NarrativePrefixPolicy.EstimateTokenCeiling(suffix)
                : Encoding.UTF8.GetByteCount(suffix);
            if (suffixCost <= selected.SuffixBudget)
            {
                return new PromptBook(
                    selected.Prefix,
                    suffix,
                    selected.Hash,
                    facts.Count,
                    maxOutput,
                    selected.Tier);
            }

            if (facts.Count > 0)
            {
                facts.RemoveAt(facts.Count - 1);
                continue;
            }

            if (limit == 0)
            {
                return turn.MakeBlueprint && selected.Tier is not ("compact" or "static")
                    ? Build(world, view, turn, input, window, "compact", 0)
                    : null;
            }

            limit = Math.Max(0, limit - 128);
        }
    }

    private static string SerializeSuffix(
        WorldBlueprint blueprint,
        StoryView view,
        StoryTurn turn,
        string role,
        string format,
        string local,
        List<string> facts,
        string input,
        int limit,
        object? worldline)
    {
        var allowedMaps = turn.MakeBlueprint ? blueprint.Regions.Select(x => x.Id).Order() : null;
        var allowedProposals = turn.Speaker == "quartermaster"
            ? "survey, parley, pursue, safeguard, patrol, revenge, omen, cordon"
            : null;
        var quoted = NarrativeText.Limit(input, limit);
        if (worldline is not null)
        {
            return JsonSerializer.Serialize(
                new
                {
                    worldline,
                    role,
                    speaker = turn.Speaker,
                    language = view.Language,
                    format,
                    performanceIsPublic = turn.PublicScene,
                    allowedMaps,
                    allowedProposals,
                    local,
                    facts,
                    quotedPlayerOrScene = quoted,
                },
                Json);
        }

        return JsonSerializer.Serialize(
            new
            {
                role,
                speaker = turn.Speaker,
                language = view.Language,
                format,
                performanceIsPublic = turn.PublicScene,
                allowedMaps,
                allowedProposals,
                local,
                facts,
                quotedPlayerOrScene = quoted,
            },
            Json);
    }

    private static object BuildDynamicWorldline(WorldChronicle world, WorldBlueprint blueprint) =>
        new
        {
            edition = world.Edition,
            premise = NarrativeText.Limit(world.Lore, 510),
            style = world.GenreName,
            genre = new[] { world.Genre.Action, world.Genre.Discovery, world.Genre.Mystery, world.Genre.Survival },
            era = blueprint.Era,
            accent = blueprint.Accent,
            genesisFaction = blueprint.Generated?.Faction,
            acts = BuildActRows(blueprint),
            regions = BuildRegionRows(blueprint),
        };

    private static string PrefixFor(WorldChronicle w, WorldBlueprint b, Manual m, string tier)
    {
        var summary = new
        {
            protocol = "openmu.chronicle/2",
            rules = m.Compact,
            premise = NarrativeText.Limit(w.Lore, tier == "compact" ? 240 : 510),
            style = w.GenreName,
            genre = new[] { w.Genre.Action, w.Genre.Discovery, w.Genre.Mystery, w.Genre.Survival },
            era = b.Era,
            accent = b.Accent,
        };
        if (tier == "compact")
        {
            return JsonSerializer.Serialize(summary, Json);
        }

        var extended = tier == "extended";
        return JsonSerializer.Serialize(
            new
            {
                summary,
                direction = m.Rules,
                playbook = extended ? m.Extended : null,
                atlasFields = "map, landmark, allegiance, local crisis",
                acts = BuildActRows(b),
                atlas = BuildRegionRows(b),
                rosterFields = "character, home region, stance, want",
                roster = b.Cast.OrderBy(p => p.Id).Select(p => new object[]
                {
                    p.Id,
                    p.Region,
                    p.Stance,
                    NarrativeText.Limit(p.Desire.En, 35),
                }),
                ties = b.Bonds
                    .OrderBy(e => e.From)
                    .ThenBy(e => e.To)
                    .Select(e => e.From + ":" + e.To + ":" + e.Kind),
                regionalGlossary = extended
                    ? b.Regions.OrderBy(r => r.Id).Select(r => new { r.Id, r.Name, r.Landmark, r.Crisis })
                    : null,
                dramatisPersonae = extended
                    ? b.Cast.OrderBy(p => p.Id).Select(
                        p => new { p.Id, p.Profession, p.Voice, p.Desire, p.Greeting })
                    : null,
                genesisFaction = b.Generated?.Faction,
            },
            Json);
    }

    private static IEnumerable<string[]> BuildActRows(WorldBlueprint blueprint) =>
        blueprint.Acts.Take(4).Select((act, index) =>
        {
            var patch = blueprint.Generated?.Acts.FirstOrDefault(p => p.Index == index);
            return new[] { patch?.Title ?? act.Title.En, patch?.Conflict ?? act.Pressure.En };
        });

    private static IEnumerable<object[]> BuildRegionRows(WorldBlueprint blueprint) =>
        blueprint.Regions.OrderBy(r => r.Id).Select(region =>
        {
            var patch = blueprint.Generated?.Regions.FirstOrDefault(p => p.Id == region.Id);
            return new object[]
            {
                region.Id,
                patch?.Landmark ?? region.Landmark.En,
                patch?.Faction ?? region.Faction.En,
                patch?.Crisis ?? region.Crisis.En,
            };
        });

    private static Manual LoadManual()
    {
        using var stream = typeof(PromptBook).Assembly.GetManifestResourceStream("OpenMU.Narrative.v2")
            ?? throw new InvalidDataException("Missing prompts.");
        var options = new JsonSerializerOptions { PropertyNameCaseInsensitive = true };
        return JsonSerializer.Deserialize<Manual>(stream, options)!;
    }

    private readonly record struct PrefixSelection(
        string Tier,
        string Prefix,
        string Hash,
        int SuffixBudget);

    private sealed record Manual(
        string Compact,
        string[] Rules,
        string[] Extended,
        Dictionary<string, string> Roles);
}
