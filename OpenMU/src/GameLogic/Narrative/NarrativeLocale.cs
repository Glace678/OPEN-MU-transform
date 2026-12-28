// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 给编年史选择语言及本地化句式。
// For、Text、FitsSpeech
// 故事导演、角色输出和世界观察都共用此语言层。
// 简繁体回退和公共台词语言检查保持一致。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Globalization;
using System.IO;
using System.Text.Json;

/// <summary>Negotiated presentation only. It never modifies server culture, player identity or permissions.</summary>
public sealed class NarrativeLocale
{
    private static readonly string[] Codes = ["en", "zh-CN", "zh-TW", "de", "es", "fr", "id", "ja", "ko", "pl", "pt",
        "ru", "tl", "uk", "vi"];
    private static readonly Lazy<Dictionary<string, string[]>> Templates = new(() =>
    {
        using var stream = typeof(NarrativeLocale).Assembly.GetManifestResourceStream("OpenMU.Narrative.Locale.v2")
            ?? throw new InvalidDataException("Missing chronicle translations.");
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
        if (string.IsNullOrEmpty(value)) return new("en");
        if (TryCode(value, out var code)) return new(code);
        if (value.StartsWith("zh-Hant", StringComparison.OrdinalIgnoreCase)
            || value.StartsWith("zh-HK", StringComparison.OrdinalIgnoreCase))
        {
            return new("zh-TW");
        }

        if (value.StartsWith("zh", StringComparison.OrdinalIgnoreCase)) return new("zh-CN");
        var dash = value.IndexOf('-');
        return new(dash > 0 && TryCode(value[..dash], out code) ? code : "en");
    }

    public string Text(string key, params object?[] args)
    {
        var values = Templates.Value[key];
        var localeIndex = this.Chinese ? 1 : 0;
        if (this.Code == "zh-TW" && values.Length > 2)
        {
            localeIndex = 2;
        }

        var template = values[localeIndex];
        return args.Length > 0 ? string.Format(CultureInfo.InvariantCulture, template, args) : template;
    }

    public string Choose(string en, string cn, string? tw = null)
    {
        if (this.Code == "zh-TW")
        {
            return tw ?? cn;
        }

        return this.Chinese ? cn : en;
    }

    public bool FitsSpeech(string text) => !this.Chinese || text.EnumerateRunes().Any(r
        => r.Value is >= 0x3400 and <= 0x9FFF or >= 0x20000 and <= 0x323AF);
    public string Genre(WorldChronicle w)
    {
        var genre = w.GenreName;
        return genre switch
        {
            "Epic adventure" => this.Text("story.defaultGenre"),
            "action" or "discovery" or "mystery" or "survival" => this.Text("route." + genre),
            _ => genre,
        };
    }
}
