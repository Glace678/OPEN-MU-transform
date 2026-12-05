// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 定义世界蓝图、城镇关系和历史人物。
// Create、Region、Classic
// 由 StoryDirector 构建，WorldLens 按语言展示。
// 角色键和地图标识与已保存的世界保持兼容。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Globalization;
using System.IO;
using System.Text.Json;

/// <summary>Persistent fiction anchored only to real regions and stock characters; an AI patch cannot alter game rules.</summary>
public sealed record WorldBlueprint(string Era, string Accent, WorldBlueprint.Pair Authority,
    WorldBlueprint.Pair Conflict,
    WorldBlueprint.Pair Motif, WorldBlueprint.Act[] Acts, WorldBlueprint.Territory[] Regions,
        WorldBlueprint.Persona[] Cast,
    WorldBlueprint.Bond[] Bonds, BlueprintPatch? Generated = null)
{
    private static readonly Lazy<Source> Content = new(Load);

    public sealed record Pair(string En, string Zh, string? Tw = null)
    {
        public string In(NarrativeLocale language) => language.Choose(this.En, this.Zh, this.Tw);
        public static Pair Join(Pair a, Pair b, string en, string cn, string tw) => new(a.En + en + b.En,
            a.Zh + cn + b.Zh, (a.Tw ?? a.Zh) + tw + (b.Tw ?? b.Zh));
    }

    public sealed record Act(Pair Title, Pair Pressure);
    public sealed record Territory(int Id, Pair Name, Pair Landmark, Pair Faction, Pair Crisis);
    public sealed record Persona(int Id, int Region, Pair Name, string Stance, Pair Profession, Pair Voice, Pair Desire,
        Pair Greeting)
    {
        public string Key => KeyFor(this.Id);
    }

    public sealed record Bond(int From, int To, string Kind, int Weight);

    public static WorldBlueprint Create(string premise, GenreProfile genre)
    {
        var c = Content.Value;
        var lower = premise.ToLowerInvariant();
        string[][] vocab =
        [
            ["bell", "road", "钟", "鐘", "旧路"], ["steam", "gear", "clock", "forge", "蒸汽", "機械", "机械", "炉", "齿轮"],
            ["deep", "sea", "tide", "drown", "海", "潮", "溺"], ["star", "astral", "orbit", "moon", "星", "月", "天穹"],
            ["god", "ragnar", "altar", "divine", "诸神", "神", "祭坛"], ["night", "lantern", "shadow", "夜", "灯", "燈", "影"],
        ];
        var scores = vocab.Select((keys, i) => (Id: i, Score: keys.Count(lower.Contains))).Where(x => x.Score > 0)
            .OrderByDescending(x => x.Score).ThenBy(x => x.Id).ToArray();
        var signature = Convert.FromHexString(NarrativeText.Digest(lower));
        var primary = scores.Length > 0 ? scores[0].Id : 1 + (signature[0] % (c.Eras.Length - 1));
        var secondary = scores.Length > 1 ? scores[1].Id : primary;
        var era = c.Eras[primary]; var echo = c.Eras[secondary];
        var acts = era.Titles.Select((title, i) => new Act(i == 3 ? echo.Titles[3] : title, i switch
        {
            0 => era.Conflict,
            1 => Pair.Join(new("Investigate the disputed", "查清", "查清"), era.Artifact, " ", " · ", " · "),
            2 => Pair.Join(new("Decide who bears the cost of", "决定由谁偿还", "決定由誰償還"), era.Debt, " ", " · ", " · "),
            3 => Pair.Join(new("Record the verdict before", "趁此异象未临，将裁决留在真实的地标", "趁此異象未臨，將裁決留在真實的地標"), echo.Motif, " ",
                " · ", " · "),
            _ => new("The survivors decide which debt they pass on.", "幸存者须决定将哪笔旧债留给后来人。", "倖存者須決定將哪筆舊債留給後來人。"),
        })).ToArray();
        var regions = c.Regions.Select(t => t with
        {
            Faction = (signature[t.Id % signature.Length] + genre.Action + t.Id) % 4 < 2 ? era.Authority : t.Faction,
            Landmark = Pair.Join(t.Landmark, echo.Artifact, " / ", " · ", " · "),
            Crisis = (t.Id + genre.Mystery) % 3 == 0 ? Pair.Join(t.Crisis, echo.Motif, " Omen: ", " 异兆：", " 異兆：")
                : t.Crisis,
        }).ToArray();
        var cast = c.Cast.Select(p => p with { Profession = Pair.Join(era.Authority, p.Profession, " / ", "的", "的") })
            .ToArray();
        return new(era.Key, echo.Key, era.Authority, era.Conflict, echo.Motif, acts, regions, cast, c.Bonds);
    }

    public static string KeyFor(int id) => "npc:canon:" + id.ToString(CultureInfo.InvariantCulture);
    public static Persona? Classic(int id) => Content.Value.Cast.FirstOrDefault(x => x.Id == id);
    public static int MapId(string key)
    {
        var at = key.IndexOf(':');
        var mapNumber = at < 0 ? key.AsSpan() : key.AsSpan(0, at);
        return int.TryParse(mapNumber, NumberStyles.None, CultureInfo.InvariantCulture, out var id) ? id : -1;
    }

    public Persona? Find(StorySpeaker speaker) => this.Cast.FirstOrDefault(p => p.Key == speaker.Key);
    public string Title(int act, NarrativeLocale locale) => this.PatchFor(locale)?.Acts.FirstOrDefault(x
        => x.Index == act)?.Title ?? this.Acts[act].Title.In(locale);
    public string ConflictAt(int act, NarrativeLocale locale) => this.PatchFor(locale)?.Acts.FirstOrDefault(x
        => x.Index == act)?.Conflict ?? this.Acts[act].Pressure.In(locale);

    public (string Name, string Landmark, string Faction, string Crisis) Region(int id, string name,
        NarrativeLocale locale)
    {
        var core = this.Regions.FirstOrDefault(x => x.Id == id);
        var patch = this.PatchFor(locale);
        var paint = patch?.Regions.FirstOrDefault(x => x.Id == id);
        return (core?.Name.In(locale) ?? name, paint?.Landmark ?? core?.Landmark.In(locale) ?? this.Motif.In(locale),
            paint?.Faction ?? patch?.Faction ?? core?.Faction.In(locale) ?? this.Authority.In(locale), paint?.Crisis
                ?? core?.Crisis.In(locale) ?? this.Conflict.In(locale));
    }

    private BlueprintPatch? PatchFor(NarrativeLocale locale) => this.Generated?.Locale == locale.Code ? this.Generated
        : null;

    private static Source Load()
    {
        using var stream = typeof(WorldBlueprint).Assembly.GetManifestResourceStream("OpenMU.Narrative.Continent.v2")
            ?? throw new InvalidDataException("Missing continent atlas.");
        using var doc = JsonDocument.Parse(stream);
        static Pair PairAt(JsonElement j) => new(j[0].GetString()!, j[1].GetString()!, j.GetArrayLength() > 2
            ? j[2].GetString() : null);
        var x = doc.RootElement;
        return new(
            x.GetProperty("territories").EnumerateArray().Select(j => new Territory(j[0].GetInt32(), PairAt(j[1]),
                PairAt(j[2]), PairAt(j[3]), PairAt(j[4]))).OrderBy(x => x.Id).ToArray(),
            x.GetProperty("cast").EnumerateArray().Select(j => new Persona(j[0].GetInt32(), j[1].GetInt32(), PairAt(
                j[2]), j[3].GetString()!, PairAt(j[4]), PairAt(j[5]), PairAt(j[6]), PairAt(j[7]))).OrderBy(x => x.Id)
                .ToArray(),
            x.GetProperty("edges").EnumerateArray().Select(j => new Bond(j[0].GetInt32(), j[1].GetInt32(),
                j[2].GetString()!, j[3].GetInt32())).OrderBy(x => x.From).ThenBy(x => x.To).ToArray(),
            x.GetProperty("eras").EnumerateArray().Select(j => new EraStyle(j[0].GetString()!, PairAt(j[1]), PairAt(
                j[2]), PairAt(j[3]), PairAt(j[4]), PairAt(j[5]), j[6].EnumerateArray().Select(PairAt).ToArray()))
                .ToArray());
    }

    private sealed record Source(Territory[] Regions, Persona[] Cast, Bond[] Bonds, EraStyle[] Eras);
    private sealed record EraStyle(string Key, Pair Authority, Pair Artifact, Pair Debt, Pair Motif, Pair Conflict,
        Pair[] Titles);
}
