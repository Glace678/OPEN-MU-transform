// <copyright file="NarrativePrefixPolicy.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 预计算与世界线无关的纯静态规则、大陆图册与人物档案前缀，并执行词元门槛与哈希校验。
// BuildStatic、EstimateTokenFloor、VerifyDigest
// 由 PromptBook 和 ModelCluster 调用，保证跨世界线与跨纪元的字节级缓存稳定性。
// 静态前缀严禁掺入可变世界线前提、蓝图补丁、当前角色、语言或会话事实。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Collections.Concurrent;
using System.IO;
using System.Text.Encodings.Web;
using System.Text.Json;

/// <summary>
/// Deterministic, worldline-invariant prefix builder and conservative multi-tokenizer floor estimator.
/// </summary>
public static class NarrativePrefixPolicy
{
    /// <summary>Default 4,096-token floor required by Gemini and Anthropic Haiku prefix caches.</summary>
    public const int DefaultCacheThresholdTokens = 4096;

    /// <summary>Maximum operator-configurable static prefix target floor in tokens.</summary>
    public const int MaxConfigurablePrefixTokens = 16384;

    private static readonly JsonSerializerOptions CanonicalJson = new()
    {
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    private static readonly string[] CommissionContracts =
    [
        "cordon: survive verified local combat then listen for a field signal at the contested passage",
        "omen: gather both inspect and listen field signs before recording the omen into the ledger",
        "parley: cross-examine two town witnesses of distinct stances without fabricating agreement",
        "patrol: inspect and record a road-mark alongside an active nearby party companion",
        "pursue: complete the genre-scaled real combat proof delta since accepting the commission",
        "revenge: defeat the exact recorded nemesis monster ID or complete the three-step field dossier",
        "safeguard: uphold a sworn oath and carry the record across to a second distinct map region",
        "survey: travel to a region different from the commission anchor and inspect its landmark",
    ];

    private static readonly Lazy<StaticSource> AuthoredSource = new(LoadStaticSource);
    private static readonly Lazy<StaticPrefixArtifact> BaseArtifact = new(
        () => CreateArtifact(DefaultCacheThresholdTokens));
    private static readonly ConcurrentDictionary<int, StaticPrefixArtifact> BucketCache = new();

    /// <summary>
    /// Returns a byte-deterministic static prefix containing only immutable rules, world atlas, and cast archives.
    /// </summary>
    /// <param name="minPrefixTokens">Requested minimum token floor (clamped to 1,024..16,384; 0 uses 4,096).</param>
    /// <returns>The cached immutable static prefix artifact.</returns>
    public static StaticPrefixArtifact BuildStatic(int minPrefixTokens = DefaultCacheThresholdTokens)
    {
        var effective = minPrefixTokens <= 0 ? DefaultCacheThresholdTokens : minPrefixTokens;
        var clamped = Math.Clamp(effective, 1024, MaxConfigurablePrefixTokens);
        var baseline = BaseArtifact.Value;
        if (clamped <= baseline.EstimatedMinTokens)
        {
            return baseline;
        }

        var bucket = Math.Min(MaxConfigurablePrefixTokens, ((clamped + 511) / 512) * 512);
        return BucketCache.GetOrAdd(bucket, CreateArtifact);
    }

    /// <summary>Estimates a conservative lower bound on token count without external tokenizer calls.</summary>
    /// <param name="text">UTF-16 string to measure.</param>
    /// <returns>Conservative minimum token estimate.</returns>
    public static int EstimateTokenFloor(string text)
    {
        var (ascii, nonAscii) = CountRuneClasses(text);
        return ((ascii * 10) / 46) + ((nonAscii * 7) / 10);
    }

    /// <summary>Estimates a conservative upper bound on token count to prevent context window overflow.</summary>
    /// <param name="text">UTF-16 string to measure.</param>
    /// <returns>Conservative maximum token estimate.</returns>
    public static int EstimateTokenCeiling(string text)
    {
        if (string.IsNullOrEmpty(text))
        {
            return 0;
        }

        var (ascii, nonAscii) = CountRuneClasses(text);
        return ((ascii * 10) / 32) + (nonAscii * 2) + 32;
    }

    /// <summary>Verifies that a prefix string still matches its expected SHA-256 hexadecimal digest.</summary>
    /// <param name="prefix">The prefix text.</param>
    /// <param name="expectedHash">The expected uppercase SHA-256 digest.</param>
    /// <returns><c>true</c> if the byte-level SHA-256 matches; otherwise, <c>false</c>.</returns>
    public static bool VerifyDigest(string prefix, string expectedHash) =>
        !string.IsNullOrEmpty(expectedHash)
        && string.Equals(NarrativeText.Digest(prefix), expectedHash, StringComparison.Ordinal);

    private static (int Ascii, int NonAscii) CountRuneClasses(string text)
    {
        if (string.IsNullOrEmpty(text))
        {
            return (0, 0);
        }

        var ascii = 0;
        var nonAscii = 0;
        foreach (var rune in text.EnumerateRunes())
        {
            if (rune.Value < 128)
            {
                ascii++;
            }
            else
            {
                nonAscii++;
            }
        }

        return (ascii, nonAscii);
    }

    private static StaticPrefixArtifact CreateArtifact(int targetMinTokens)
    {
        var src = AuthoredSource.Value;
        var referenceNotes = BuildCalibrationNotes(src, targetMinTokens);
        var prefix = SerializeCatalog(src, referenceNotes);
        while (EstimateTokenFloor(prefix) < targetMinTokens && referenceNotes.Count < 256)
        {
            AppendCalibrationCycle(src, referenceNotes);
            prefix = SerializeCatalog(src, referenceNotes);
        }

        var bytes = Encoding.UTF8.GetByteCount(prefix);
        var digest = NarrativeText.Digest(prefix);
        return new StaticPrefixArtifact(
            prefix,
            digest,
            bytes,
            EstimateTokenFloor(prefix),
            EstimateTokenCeiling(prefix),
            targetMinTokens);
    }

    private static List<string> BuildCalibrationNotes(StaticSource src, int targetMinTokens)
    {
        if (targetMinTokens <= DefaultCacheThresholdTokens)
        {
            return [];
        }

        var notes = new List<string>(32);
        AppendCalibrationCycle(src, notes);
        return notes;
    }

    private static void AppendCalibrationCycle(StaticSource src, List<string> notes)
    {
        var pass = (notes.Count / Math.Max(1, src.Territories.Length)) + 1;
        const string SuffixRule =
            "rule=Dynamic worldline overrides in suffix.worldline supersede default era paint without new gates.";
        foreach (var territory in src.Territories)
        {
            var castIds = src.Cast.Where(c => c.Region == territory.Id).Select(c => c.Id);
            var castLabel = string.Join(",", castIds);
            var holder = castLabel.Length > 0 ? castLabel : "roaming-witness";
            notes.Add(
                $"anchor#{pass}.{territory.Id}: map={territory.Name[0]}/{territory.Name[1]} "
                + $"landmark={territory.Landmark[0]} allegiance={territory.Faction[0]} "
                + $"crisis={territory.Crisis[0]} residentCast=[{holder}] {SuffixRule}");
        }
    }

    private static string SerializeCatalog(StaticSource src, List<string> calibrationNotes)
    {
        const string BoundaryNote =
            "Immutable engine rules, canonical atlas, and cast dossier. "
            + "Active worldline state and turn facts arrive in user suffix.";
        return JsonSerializer.Serialize(
            new
            {
                protocol = "openmu.chronicle/2.static",
                cacheBoundary = BoundaryNote,
                compact = src.Compact,
                direction = src.Rules,
                playbook = src.Extended,
                roleContracts = src.Roles,
                commissions = CommissionContracts,
                eras = src.Eras,
                territories = src.Territories,
                dramatisPersonae = src.Cast,
                bonds = src.Bonds,
                referenceNotes = calibrationNotes.Count > 0 ? calibrationNotes : null,
            },
            CanonicalJson);
    }

    private static StaticSource LoadStaticSource()
    {
        var assembly = typeof(NarrativePrefixPolicy).Assembly;
        using var promptStream = assembly.GetManifestResourceStream("OpenMU.Narrative.v2")
            ?? throw new InvalidDataException("Missing prompts.");
        var promptOpts = new JsonSerializerOptions { PropertyNameCaseInsensitive = true };
        var rawManual = JsonSerializer.Deserialize<RawManual>(promptStream, promptOpts)
            ?? throw new InvalidDataException("Invalid prompts.");

        using var atlasStream = assembly.GetManifestResourceStream("OpenMU.Narrative.Continent.v2")
            ?? throw new InvalidDataException("Missing continent atlas.");
        using var atlasDoc = JsonDocument.Parse(atlasStream);
        var root = atlasDoc.RootElement;

        var roles = new SortedDictionary<string, string>(rawManual.Roles, StringComparer.Ordinal);
        return new StaticSource(
            rawManual.Compact,
            rawManual.Rules,
            rawManual.Extended,
            roles,
            ReadEras(root),
            ReadTerritories(root),
            ReadCast(root),
            ReadBonds(root));
    }

    private static StaticEra[] ReadEras(JsonElement root) =>
        root.GetProperty("eras")
            .EnumerateArray()
            .Select(e => new StaticEra(
                e[0].GetString()!,
                ReadTriplet(e[1]),
                ReadTriplet(e[2]),
                ReadTriplet(e[3]),
                ReadTriplet(e[4]),
                ReadTriplet(e[5]),
                e[6].EnumerateArray().Select(ReadTriplet).ToArray()))
            .OrderBy(e => e.Key, StringComparer.Ordinal)
            .ToArray();

    private static StaticTerritory[] ReadTerritories(JsonElement root) =>
        root.GetProperty("territories")
            .EnumerateArray()
            .Select(t => new StaticTerritory(
                t[0].GetInt32(),
                ReadTriplet(t[1]),
                ReadTriplet(t[2]),
                ReadTriplet(t[3]),
                ReadTriplet(t[4])))
            .OrderBy(t => t.Id)
            .ToArray();

    private static StaticPersona[] ReadCast(JsonElement root) =>
        root.GetProperty("cast")
            .EnumerateArray()
            .Select(c => new StaticPersona(
                c[0].GetInt32(),
                c[1].GetInt32(),
                ReadTriplet(c[2]),
                c[3].GetString()!,
                ReadTriplet(c[4]),
                ReadTriplet(c[5]),
                ReadTriplet(c[6]),
                ReadTriplet(c[7])))
            .OrderBy(c => c.Id)
            .ToArray();

    private static string[] ReadBonds(JsonElement root) =>
        root.GetProperty("edges")
            .EnumerateArray()
            .Select(b => (
                From: b[0].GetInt32(),
                To: b[1].GetInt32(),
                Kind: b[2].GetString()!,
                Weight: b[3].GetInt32()))
            .OrderBy(b => b.From)
            .ThenBy(b => b.To)
            .Select(b => $"{b.From}:{b.To}:{b.Kind}:{b.Weight}")
            .ToArray();

    private static string[] ReadTriplet(JsonElement node) =>
        node.EnumerateArray().Select(item => item.GetString()!).ToArray();

    /// <summary>Immutable precomputed static prefix payload, UTF-8 size, token bounds, and SHA-256.</summary>
    /// <param name="Prefix">Canonical UTF-8 JSON prefix text.</param>
    /// <param name="Hash">Uppercase hex SHA-256 digest over UTF-8 bytes of <paramref name="Prefix"/>.</param>
    /// <param name="Utf8Bytes">Exact UTF-8 byte length of <paramref name="Prefix"/>.</param>
    /// <param name="EstimatedMinTokens">Conservative token lower bound across mainstream tokenizers.</param>
    /// <param name="EstimatedMaxTokens">Conservative token upper bound for window reservation.</param>
    /// <param name="TargetMinTokens">Configured target token floor satisfied by this artifact.</param>
    public sealed record StaticPrefixArtifact(
        string Prefix,
        string Hash,
        int Utf8Bytes,
        int EstimatedMinTokens,
        int EstimatedMaxTokens,
        int TargetMinTokens);

    private sealed record RawManual(
        string Compact,
        string[] Rules,
        string[] Extended,
        Dictionary<string, string> Roles);

    private sealed record StaticEra(
        string Key,
        string[] Authority,
        string[] Artifact,
        string[] Debt,
        string[] Motif,
        string[] Conflict,
        string[][] Titles);

    private sealed record StaticTerritory(
        int Id,
        string[] Name,
        string[] Landmark,
        string[] Faction,
        string[] Crisis);

    private sealed record StaticPersona(
        int Id,
        int Region,
        string[] Name,
        string Stance,
        string[] Profession,
        string[] Voice,
        string[] Desire,
        string[] Greeting);

    private sealed record StaticSource(
        string Compact,
        string[] Rules,
        string[] Extended,
        SortedDictionary<string, string> Roles,
        StaticEra[] Eras,
        StaticTerritory[] Territories,
        StaticPersona[] Cast,
        string[] Bonds);
}
