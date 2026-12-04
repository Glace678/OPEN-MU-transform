// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

/// <summary>Immutable evidence sampled on the player's serialized packet path. No live game object crosses the boundary.</summary>
public sealed record StoryView(string Family, Guid Character, bool CanDirect, string MapKey, string MapName,
    string[] Neighbours, StorySpeaker[] Speakers, int Level, string Language, DateTimeOffset Now, CombatSample Combat, string? VisibleRelic = null, int Profession = 0);

/// <summary>Key includes a stable map and spawn identity (or the server-owned bot character id).</summary>
public sealed record StorySpeaker(string Key, string Name, string Stance, bool Companion = false);

/// <summary>A coalesced, saturating sample of kills credited by the server, never by a client command.</summary>
public sealed record CombatSample(int Kills = 0, string? Boss = null, Guid Epoch = default, int BossAt = 0);

/// <summary>No executable model output. A turn contains display prose and a finite, server-selected set of facts.</summary>
public sealed record StoryTurn(string Role, string Speaker, string Text, string[] Evidence, bool Generate = false, string? Partner = null);
