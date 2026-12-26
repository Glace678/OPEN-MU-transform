// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 保存世界版本与角色当前卷章进度。
// EnsureBlueprint 与角色进度记录
// ChronicleStore 序列化，StoryDirector 管理状态变化。
// 保留既有持久字段和有界集合的含义。

namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>An independent, bounded timeline projection. It never references a live character or base configuration row.</summary>
public sealed class WorldChronicle
{
    public const int MaxHeroes = 512;
    public long Revision { get; set; }
    public int Edition { get; set; } = 1;
    public string Lore { get; set; } = "Beneath the continent, an ancient bell counts roads that have disappeared.";
    public GenreProfile Genre { get; set; } = GenreProfile.Adventure;
    public string GenreName { get; set; } = "Epic adventure";
    public WorldBlueprint? Blueprint { get; set; }
    public WorldBlueprint EnsureBlueprint() => this.Blueprint ??= WorldBlueprint.Create(this.Lore, this.Genre);
    public Dictionary<Guid, HeroArc> Heroes { get; set; } = new();
    public Dictionary<string, string> Legacies { get; set; } = new(StringComparer.Ordinal);
    public WitnessNetwork Witnesses { get; set; } = new();
    public List<string> Archives { get; set; } = [];
    public int Confluences { get; set; }

    public sealed record Nemesis(int Monster, string Region, int Rebuffs, int Clashes, bool Avenged,
        DateTimeOffset Last);

    public sealed class HeroArc
    {
        public string Anchor { get; set; } = string.Empty;
        public int Chapter { get; set; }
        public int Book { get; set; } = 1;
        public int BookStartKills { get; set; }
        public int Profession { get; set; }
        public int Seals { get; set; }
        public int PendingRewardSeals { get; set; }
        public string? LastCommission { get; set; }
        public string? Offer { get; set; }
        public Guid OfferKey { get; set; }
        public QuestBoard.Job? Assignment { get; set; }
        public int Kills { get; set; }
        public Guid CombatEpoch { get; set; }
        public int LastCombatMark { get; set; }
        public Dictionary<int, Nemesis> Nemeses { get; set; } = new();
        public int LastSample { get; set; }
        public string? EarlyBoss { get; set; }
        public HashSet<string> Observed { get; set; } = new(StringComparer.Ordinal);
        public HashSet<string> Consulted { get; set; } = new(StringComparer.Ordinal);
        public HashSet<string> WitnessStances { get; set; } = new(StringComparer.Ordinal);
        public string? LastRelic { get; set; }
        public int Evidence { get; set; }
        public bool Pledged { get; set; }
        public bool Kept { get; set; }
        public bool Accounted { get; set; }
        public int Pressure { get; set; }
        public int Respite { get; set; }
        public int Beats { get; set; }
        public int LastEdition { get; set; }
    }
}
