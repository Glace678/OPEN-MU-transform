// <copyright file="WorldChronicle.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 保存世界版本、角色当前卷章进度与备份同步元数据。
// EnsureBlueprint 与角色进度记录
// ChronicleStore 序列化，StoryDirector 管理状态变化。
// 保留既有持久字段和有界集合的含义。

namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>
/// An independent, bounded timeline projection. It never references a live character or base configuration row.
/// </summary>
public sealed class WorldChronicle
{
    /// <summary>Maximum number of distinct hero arcs tracked per worldline.</summary>
    public const int MaxHeroes = 512;

    /// <summary>Gets or sets the monotonically increasing optimistic concurrency revision.</summary>
    public long Revision { get; set; }

    /// <summary>Gets or sets the world edition incremented when founders reshape theme or genre.</summary>
    public int Edition { get; set; } = 1;

    /// <summary>Gets or sets the active world premise prose.</summary>
    public string Lore { get; set; } = "Beneath the continent, an ancient bell counts roads that have disappeared.";

    /// <summary>Gets or sets the four-axis mechanical genre profile.</summary>
    public GenreProfile Genre { get; set; } = GenreProfile.Adventure;

    /// <summary>Gets or sets the display name of the active genre.</summary>
    public string GenreName { get; set; } = "Epic adventure";

    /// <summary>Gets or sets the authored and optionally AI-patched world blueprint.</summary>
    public WorldBlueprint? Blueprint { get; set; }

    /// <summary>Gets or sets per-character chapter progress keyed by character ID.</summary>
    public Dictionary<Guid, HeroArc> Heroes { get; set; } = new();

    /// <summary>Gets or sets household oath legacies keyed by digested account family ID.</summary>
    public Dictionary<string, string> Legacies { get; set; } = new(StringComparer.Ordinal);

    /// <summary>Gets or sets the witness rumor graph and private correspondence store.</summary>
    public WitnessNetwork Witnesses { get; set; } = new();

    /// <summary>Gets or sets bounded historical summaries of retired editions.</summary>
    public List<string> Archives { get; set; } = [];

    /// <summary>Gets or sets the count of completed chapter-4 convergences in this worldline.</summary>
    public int Confluences { get; set; }

    /// <summary>Gets or sets the logical timeline key recorded for backup and snapshot reconciliation.</summary>
    public string? TimelineKey { get; set; }

    /// <summary>Gets or sets the UTC timestamp when this revision was committed.</summary>
    public DateTimeOffset UpdatedAtUtc { get; set; }

    /// <summary>Returns the existing blueprint or creates one from current lore and genre.</summary>
    /// <returns>The active <see cref="WorldBlueprint"/>.</returns>
    public WorldBlueprint EnsureBlueprint() =>
        this.Blueprint ??= WorldBlueprint.Create(this.Lore, this.Genre);

    /// <summary>Tracks a recurring monster adversary bound to verified combat outcomes.</summary>
    /// <param name="Monster">Monster definition number.</param>
    /// <param name="Region">Map key where the rivalry began.</param>
    /// <param name="Rebuffs">Number of player defeats against this adversary.</param>
    /// <param name="Clashes">Total recorded clashes.</param>
    /// <param name="Avenged">Whether the adversary was subsequently defeated.</param>
    /// <param name="Last">UTC timestamp of the latest clash.</param>
    public sealed record Nemesis(
        int Monster,
        string Region,
        int Rebuffs,
        int Clashes,
        bool Avenged,
        DateTimeOffset Last);

    /// <summary>Per-character narrative progression state within a worldline.</summary>
    public sealed class HeroArc
    {
        /// <summary>Gets or sets the home map key where the current volume opened.</summary>
        public string Anchor { get; set; } = string.Empty;

        /// <summary>Gets or sets the current act/chapter index (0..4).</summary>
        public int Chapter { get; set; }

        /// <summary>Gets or sets the current volume number (1-based).</summary>
        public int Book { get; set; } = 1;

        /// <summary>Gets or sets the cumulative kill baseline when the current volume started.</summary>
        public int BookStartKills { get; set; }

        /// <summary>Gets or sets the character class number snapshot.</summary>
        public int Profession { get; set; }

        /// <summary>Gets or sets the number of earned memorial seals (0..3).</summary>
        public int Seals { get; set; }

        /// <summary>Gets or sets the kind of the most recently completed commission.</summary>
        public string? LastCommission { get; set; }

        /// <summary>Gets or sets the currently offered unsigned commission kind.</summary>
        public string? Offer { get; set; }

        /// <summary>Gets or sets the correlation token for the active commission offer.</summary>
        public Guid OfferKey { get; set; }

        /// <summary>Gets or sets the active accepted commission job.</summary>
        public QuestBoard.Job? Assignment { get; set; }

        /// <summary>Gets or sets cumulative verified monster kills in this timeline.</summary>
        public int Kills { get; set; }

        /// <summary>Gets or sets the session combat epoch used for deduplicating kill deltas.</summary>
        public Guid CombatEpoch { get; set; }

        /// <summary>Gets or sets the highest processed combat mark sequence number in the current epoch.</summary>
        public int LastCombatMark { get; set; }

        /// <summary>Gets or sets active and avenged nemeses keyed by monster definition number.</summary>
        public Dictionary<int, Nemesis> Nemeses { get; set; } = new();

        /// <summary>Gets or sets the last sampled session kill count.</summary>
        public int LastSample { get; set; }

        /// <summary>Gets or sets an early boss victory identifier that bridges proof requirements.</summary>
        public string? EarlyBoss { get; set; }

        /// <summary>Gets or sets map keys where field investigations were performed.</summary>
        public HashSet<string> Observed { get; set; } = new(StringComparer.Ordinal);

        /// <summary>Gets or sets witness speaker keys consulted during the current volume.</summary>
        public HashSet<string> Consulted { get; set; } = new(StringComparer.Ordinal);

        /// <summary>Gets or sets distinct witness stances compared during the current volume.</summary>
        public HashSet<string> WitnessStances { get; set; } = new(StringComparer.Ordinal);

        /// <summary>Gets or sets the most recent equipped excellent/ancient relic witnessed in town.</summary>
        public string? LastRelic { get; set; }

        /// <summary>Gets or sets the bitmask of local inspect/listen/record field proofs (0..7).</summary>
        public int Evidence { get; set; }

        /// <summary>Gets or sets a value indicating whether an oath has been pledged in this volume.</summary>
        public bool Pledged { get; set; }

        /// <summary>Gets or sets a value indicating whether the pledged oath was kept rather than broken.</summary>
        public bool Kept { get; set; }

        /// <summary>Gets or sets a value indicating whether the oath verdict has been settled.</summary>
        public bool Accounted { get; set; }

        /// <summary>Gets or sets the dramatic pacing pressure meter (0..100).</summary>
        public int Pressure { get; set; }

        /// <summary>Gets or sets remaining respite beats after high-pressure peaks.</summary>
        public int Respite { get; set; }

        /// <summary>Gets or sets total investigation beats completed.</summary>
        public int Beats { get; set; }

        /// <summary>Gets or sets the last world edition observed by this hero.</summary>
        public int LastEdition { get; set; }
    }
}
