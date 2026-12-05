// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Globalization;
using System.IO;
using System.Text.Json;

/// <summary>Negotiated presentation only. It never modifies server culture, player identity or permissions.</summary>
public sealed class NarrativeLocale
{
    private static readonly string[] Codes = ["en", "zh-CN", "zh-TW", "de", "es", "fr", "id", "ja", "ko", "pl", "pt", "ru", "tl", "uk", "vi"];
    private static readonly Lazy<Dictionary<string, string[]>> Templates = new(() =>
    {
        using var stream = typeof(NarrativeLocale).Assembly.GetManifestResourceStream("OpenMU.Narrative.Locale.v2") ?? throw new InvalidDataException("Missing chronicle translations.");
        return JsonSerializer.Deserialize<Dictionary<string, string[]>>(stream)!;
    });

    private NarrativeLocale(string code) => this.Code = code;
    public string Code { get; }
    public bool Chinese => this.Code.StartsWith("zh-", StringComparison.Ordinal);

    public static bool TryCode(string? input, out string code)
    {
        code = Codes.FirstOrDefault(x => string.Equals(x, input, StringComparison.OrdinalIgnoreCase)) ?? "";
        return code.Length != 0;
    }

    public static NarrativeLocale For(string? value)
    {
        if (TryCode(value, out var code)) return new(code);
        if (value?.StartsWith("zh-Hant", StringComparison.OrdinalIgnoreCase) == true || value?.StartsWith("zh-HK", StringComparison.OrdinalIgnoreCase) == true) return new("zh-TW");
        if (value?.StartsWith("zh", StringComparison.OrdinalIgnoreCase) == true) return new("zh-CN");
        return new(value is not null && TryCode(value.Split('-')[0], out code) ? code : "en");
    }

    public string Text(string key, params object?[] args)
    {
        var values = Templates.Value[key];
        var i = this.Code == "zh-TW" && values.Length > 2 ? 2 : this.Chinese ? 1 : 0;
        return args.Length > 0 ? string.Format(CultureInfo.InvariantCulture, values[i], args) : values[i];
    }

    public string Choose(string en, string cn, string? tw = null) => this.Code == "zh-TW" ? tw ?? cn : this.Chinese ? cn : en;
    public bool FitsSpeech(string text) => !this.Chinese || text.EnumerateRunes().Any(r => r.Value is >= 0x3400 and <= 0x9FFF or >= 0x20000 and <= 0x323AF);
    public string Genre(WorldChronicle w) => w.GenreName is "Epic adventure" or "action" or "discovery" or "mystery" or "survival"
        ? this.Text(w.GenreName == "Epic adventure" ? "story.defaultGenre" : "route." + w.GenreName) : w.GenreName;
}
