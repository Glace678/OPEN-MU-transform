// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 故事处理看得到的玩家与世界状态快照。
// StoryView 和 StorySpeaker 记录
// 由游戏服务器截取，导演和模型只读。
// 保持公开、私人信息分界与时间来源。

namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Immutable authorized snapshot; no live engine object is accessible to a model worker.</summary>
public sealed record StoryView(string Family, Guid Character, bool CanDirect, string MapKey, string MapName,
    string[] Neighbours, StorySpeaker[] Speakers, int Level, string Language, DateTimeOffset Now, CombatSample Combat,
    string? VisibleRelic = null, int Profession = 0, bool PermitInterjection = false)
{
    public NarrativeLocale Locale => NarrativeLocale.For(this.Language);
}

public sealed record StorySpeaker(string Key, string Name, string Stance, bool Companion = false);
public sealed record CombatSample(int Kills = 0, string? Boss = null, Guid Epoch = default, int BossAt = 0,
    CombatMark[]? Marks = null);
public enum CombatMarkKind { HostileClash, Defeat, Victory }
public sealed record CombatMark(int Sequence, int MonsterId, string Site, CombatMarkKind Kind, bool Strong = false);
public sealed record ChroniclePanel(string Title, string World, string Objective);

/// <summary>Server-selected evidence and presentation. No executable model actions.</summary>
public sealed record StoryTurn(string Role, string Speaker, string Text, string[] Evidence, bool Generate = false,
    string? Partner = null,
    string[]? PartnerFacts = null, bool PublicScene = false, bool MakeBlueprint = false, ChroniclePanel? Panel = null,
        WitnessNetwork.DigestTarget? Digest = null, string? PrivateNotice = null);
