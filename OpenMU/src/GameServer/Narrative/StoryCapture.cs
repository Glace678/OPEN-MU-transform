// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 从在线角色与场景生成叙事快照。
// Snapshot
// StoryHost 读地图、可见角色和允许的战斗摘要。
// NPC 距离和公开权限决定快照可见范围。

namespace MUnique.OpenMU.GameServer.Narrative;

using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameServer.RemoteView;

/// <summary>Identity, role, range and map links are resolved from the server; no client-provided account, NPC or reward ids.</summary>
internal static class StoryCapture
{
    internal static string? World(RemotePlayer p, string scope, int slot, out bool founder)
    {
        founder = false;
        if (p.Account is not { } account) return null;
        var owner = account.LoginName;
        if (scope == "party")
        {
            if (p.Party?.PartyMaster is not Player { Account: { } lead } master) return null;
            owner = lead.LoginName;
            founder = ReferenceEquals(master, p);
        }
        else if (scope == "realm") { owner = "public"; founder =
            account.State is AccountState.GameMaster or AccountState.GameMasterInvisible; }
        else if (scope == "family") founder = true;
        else return null;
        return $"{p.GameServerContext.Id}/{scope}/{NarrativeText.Digest(owner.ToUpperInvariant())}/{slot}";
    }

    internal static StoryView Snapshot(RemotePlayer p, StorySession s, bool founder)
    {
        var map = p.CurrentMap!;
        var region = MapKey(map.Definition);
        var locale = NarrativeLocale.For(s.Language ?? p.Culture.Name);
        var culture = System.Globalization.CultureInfo.GetCultureInfo(locale.Code);
        var speakers = map.GetNpcsInRange(p.Position, 3).Where(n
            => n.Definition.ObjectKind is NpcObjectKind.PassiveNpc or NpcObjectKind.Guard && p.GetDistanceTo(n) <= 3)
            .OrderBy(n => p.GetDistanceTo(n)).ThenBy(n => n.Id).Take(4)
            .Select(npc =>
            {
                if (WorldBlueprint.Classic(npc.Definition.Number) is { } voice)
                {
                    return new StorySpeaker(voice.Key, voice.Name.In(locale), voice.Stance);
                }

                var key =
                    $"npc:{region}:{npc.Definition.Number}:{npc.SpawnArea.X1}:{npc.SpawnArea.Y1}:{npc.SpawnIndex}";
                var translation = npc.Definition.Designation.GetTranslation(culture);
                var alias = translation is not null && locale.FitsSpeech(translation)
                    ? translation
                    : locale.Choose("Town witness", "城镇见证人", "城鎮見證人");
                var stance = NaturalStance(npc.Definition.Number, npc.SpawnArea.X1, npc.SpawnArea.Y1);
                return new StorySpeaker(key, alias, stance);
            })
            .DistinctBy(npc => npc.Key)
            .ToList();
        AppendCompanionSpeakers(p, map, speakers);
        var roads = map.Definition.EnterGates.Where(g => g.TargetGate?.Map != null)
            .Select(g => MapKey(g.TargetGate!.Map!)).Distinct(StringComparer.Ordinal).Order(StringComparer.Ordinal)
                .Take(32).ToArray();
        return new(NarrativeText.Digest(p.Account!.LoginName.ToUpperInvariant()), p.SelectedCharacter!.Id, founder,
            region,
            map.Definition.Name.GetTranslation(culture) is { } name && locale.FitsSpeech(name) ? name : locale.Choose(
                "Uncharted region","未测绘地域","未測繪地域"),
            roads, speakers.ToArray(), p.Level, locale.Code, DateTimeOffset.UtcNow, s.Sample(),
            p.SelectedCharacter.Inventory?.Items.Where(i => i.ItemSlot < 12 && (i.IsExcellent() || i.IsAncient()))
                .OrderBy(i => i.ItemSlot).Select(i => i.Definition?.Name.GetTranslation(culture)).FirstOrDefault(),
            p.SelectedCharacter.CharacterClass?.Number ?? 0);
    }

    private static void AppendCompanionSpeakers(RemotePlayer player, GameMap map, List<StorySpeaker> speakers)
    {
        if (player.Party is not { } party)
        {
            return;
        }

        var addedCount = 0;
        foreach (var bot in party.PartyList.OfType<BotPlayer>())
        {
            if (bot.CurrentMap != map || player.GetDistanceTo(bot) > 8)
            {
                continue;
            }

            var companion = bot.SelectedCharacter;
            if (companion is null)
            {
                continue;
            }

            var companionId = companion.Id;
            speakers.Add(new(
                "bot:" + companionId.ToString("N"),
                companion.Name ?? string.Empty,
                NaturalStance(companionId.GetHashCode(), 0, 0),
                true));
            if (++addedCount == 3)
            {
                break;
            }
        }
    }

    internal static bool MayReload(RemotePlayer p) => p.Account is { } a &&
        (a.State is AccountState.GameMaster or AccountState.GameMasterInvisible || SoloTides.IsEnabled(
            p.GameContext.Configuration) &&
            string.Equals(Environment.GetEnvironmentVariable("OPENMU_BIND_ADDRESS"),"127.0.0.1",
                StringComparison.Ordinal) &&
            string.Equals(Environment.GetEnvironmentVariable("OPENMU_LOCAL_GAME_USERNAME"),a.LoginName,
                StringComparison.OrdinalIgnoreCase));
    internal static string MapKey(GameMapDefinition map) => $"{map.Number}:{map.Discriminator}";
    private static string NaturalStance(int n,int x,int y) => ((uint)((n*397)^(x*31)^y)%3) switch { 0 => "skeptic", 1
        => "keeper", _ => "pathfinder" };
}
