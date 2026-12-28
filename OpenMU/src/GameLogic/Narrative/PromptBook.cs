// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 组装模型共享前缀与当前角色请求后缀。
// Build
// 接受世界快照和回合事实，交给 ProviderTransport。
// 上下文预算基于 tokens；不把本地估计当作提供方命中。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Text.Encodings.Web;
using System.Text.Json;

/// <summary>Suffix visibility is separate from the revision-scoped shared writing reference.</summary>
public sealed record PromptBook(string Prefix,string Suffix,string Hash,int Facts,int MaxOutput = 300,string Tier =
    "compact")
{
    private static readonly JsonSerializerOptions Json = new() { Encoder =
        JavaScriptEncoder.UnsafeRelaxedJsonEscaping };
    private static readonly Lazy<Manual> Rules = new(() =>
    {
        using var s = typeof(PromptBook).Assembly.GetManifestResourceStream("OpenMU.Narrative.v2")
            ?? throw new InvalidDataException("Missing prompts.");
        return JsonSerializer.Deserialize<Manual>(s,new JsonSerializerOptions { PropertyNameCaseInsensitive = true })!;
    });

    public static PromptBook? Build(WorldChronicle w,StoryView v,StoryTurn t,string input,int window,string profile =
        "auto", int minimumTokens = 4096)
    {
        var m = Rules.Value; var b = w.EnsureBlueprint();
        if (!m.Roles.TryGetValue(t.Role,out var role)) return null;
        var max = t.Role == "reflection" ? 160 : 300;
        if (t.MakeBlueprint)
        {
            max = 1050;
        }

        int budget = Math.Min(window,131072)-max-530;
        string tier = "compact";
        if (window >= 8192 && profile != "compact")
        {
            tier = window >= 32768 && profile == "extended" ? "extended" : "long";
        }

        var shared = profile == "shared" ? SharedWritingReference.For(minimumTokens) : null;
        if (shared is not null && Encoding.UTF8.GetByteCount(shared.Text) + 6000 <= budget)
            tier = "shared";
        var prefix = tier == "shared" ? shared!.Text : PrefixFor(w,b,m,tier);
        var prefixBytes = Encoding.UTF8.GetByteCount(prefix);
        var sharedWorldPrefix = tier == "shared" ? PrefixFor(w, b, m, "long") : null;
        var facts = t.Evidence.Take(16).Select(s => NarrativeText.Limit(s,240)).ToList();
        var limit = t.MakeBlueprint ? 610 : 560; var local = b.Region(WorldBlueprint.MapId(v.MapKey),v.MapName,
            v.Locale);
        var format = t.MakeBlueprint ?
            "{\"faction\":string,\"acts\":[{\"index\":0..3,\"title\":string,\"conflict\":string}],\"regions\":[{\"id\":map,\"landmark\":string,\"faction\":string,\"crisis\":string}],\"rumors\":[{\"region\":map,\"line\":string}]} Four distinct acts; 1–3 regions and 2–3 rumors. Max UTF-8 bytes: faction 54, title or landmark 64, conflict/crisis/line 132." :
            "{\"act\":\"say|ask|recall|bridge|escort|hold\",\"line\":\"character speech\",\"facts\":[0],\"proposal\":\"optional for commission\"}";
        while (true)
        {
            var suffix = JsonSerializer.Serialize(new
            {
                role,speaker = t.Speaker, language = v.Language, format, performanceIsPublic = t.PublicScene,
                allowedMaps = t.MakeBlueprint ? b.Regions.Select(x => x.Id).Order() : null,
                allowedProposals = t.Speaker == "quartermaster"
                    ? "survey, parley, pursue, safeguard, patrol, revenge, omen, cordon" : null,
                local = NarrativeText.Limit(local.Name + " / " + local.Landmark + " / " + local.Faction,204),
                facts, quotedPlayerOrScene = NarrativeText.Limit(input,limit),
            },Json);
            if (sharedWorldPrefix is not null)
                suffix = "{\"world\":" + sharedWorldPrefix + ",\"turn\":" + suffix + "}";
            if (prefixBytes + Encoding.UTF8.GetByteCount(suffix) <= budget)
                return new(prefix,suffix,NarrativeText.Digest(prefix),facts.Count,max,tier);
            if (facts.Count > 0) { facts.RemoveAt(facts.Count-1); continue; }
            if (limit == 0) return tier != "compact" ? Build(w,v,t,input,window,"compact") : null;
            limit = Math.Max(0,limit-128);
        }
    }

    private static string PrefixFor(WorldChronicle w,WorldBlueprint b,Manual m,string tier)
    {
        var summary = new { protocol = "openmu.chronicle/2", rules=m.Compact, premise = NarrativeText.Limit(w.Lore,
            tier == "compact" ? 240 : 510),
            style = w.GenreName, genre = new[] { w.Genre.Action,w.Genre.Discovery,w.Genre.Mystery,w.Genre.Survival },
                era=b.Era, accent=b.Accent };
        if (tier == "compact") return JsonSerializer.Serialize(summary,Json);
        bool extended = tier == "extended";
        return JsonSerializer.Serialize(new
        {
            summary, direction=m.Rules, playbook=extended ? m.Extended : null,
            atlasFields="map, landmark, allegiance, local crisis",
            acts=b.Acts.Take(4).Select((a,i) =>
            {
                var patch=b.Generated?.Acts.FirstOrDefault(p=>p.Index==i);
                return new[] { patch?.Title ?? a.Title.En,patch?.Conflict ?? a.Pressure.En };
            }),
            atlas=b.Regions.OrderBy(r=>r.Id).Select(r=>
            {
                var patch=b.Generated?.Regions.FirstOrDefault(p=>p.Id==r.Id);
                return new object[] {r.Id,patch?.Landmark ?? r.Landmark.En,patch?.Faction ?? r.Faction.En,patch?.Crisis
                    ?? r.Crisis.En};
            }),
            rosterFields="character, home region, stance, want",
            roster=b.Cast.OrderBy(p=>p.Id).Select(p=>new object[] {p.Id,p.Region,p.Stance,NarrativeText.Limit(
                p.Desire.En,35)}),
            ties=b.Bonds.OrderBy(e=>e.From).ThenBy(e=>e.To).Select(e=>e.From+":"+e.To+":"+e.Kind),
            regionalGlossary=extended ? b.Regions.OrderBy(r=>r.Id).Select(r=>new {r.Id,r.Name,r.Landmark,r.Crisis})
                : null,
            dramatisPersonae=extended ? b.Cast.OrderBy(p=>p.Id).Select(p=>new {p.Id,p.Profession,p.Voice,p.Desire,
                p.Greeting}) : null,
            genesisFaction=b.Generated?.Faction,
        },Json);
    }

    private sealed record Manual(string Compact,string[] Rules,string[] Extended,Dictionary<string,string> Roles);
}
