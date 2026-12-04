// Licensed under the MIT License. See LICENSE in the project root.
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
        else if (scope == "realm") { owner = "public"; founder = account.State is AccountState.GameMaster or AccountState.GameMasterInvisible; }
        else if (scope == "family") founder = true;
        else return null;
        return $"{p.GameServerContext.Id}/{scope}/{NarrativeText.Digest(owner.ToUpperInvariant())}/{slot}";
    }

    internal static StoryView Snapshot(RemotePlayer p, StorySession s, bool founder)
    {
        var map = p.CurrentMap!;
        var region = MapKey(map.Definition);
        var speakers = map.GetNpcsInRange(p.Position, 3).Where(n => n.Definition.ObjectKind is NpcObjectKind.PassiveNpc or NpcObjectKind.Guard && p.GetDistanceTo(n) <= 3)
            .OrderBy(n => p.GetDistanceTo(n)).ThenBy(n => n.Id).Take(4)
            .Select(n => new StorySpeaker($"npc:{region}:{n.Definition.Number}:{n.SpawnArea.X1}:{n.SpawnArea.Y1}:{n.SpawnIndex}",
                n.Definition.Designation.GetTranslation(p.Culture) ?? n.Definition.Number.ToString(System.Globalization.CultureInfo.InvariantCulture), Stance(n.Definition.Number))).ToList();
        if (p.Party is { } party)
        {
            foreach (var bot in party.PartyList.OfType<BotPlayer>().Where(x => x.CurrentMap == map && x.SelectedCharacter != null && p.GetDistanceTo(x) <= 8).Take(3))
                speakers.Add(new("bot:" + bot.SelectedCharacter!.Id.ToString("N"), bot.Name, Stance(bot.SelectedCharacter.Id.ToByteArray()[0]), true));
        }
        var roads = map.Definition.EnterGates.Where(g => g.TargetGate?.Map != null)
            .Select(g => MapKey(g.TargetGate!.Map!)).Distinct(StringComparer.Ordinal).Order(StringComparer.Ordinal).Take(32).ToArray();
        return new(NarrativeText.Digest(p.Account!.LoginName.ToUpperInvariant()), p.SelectedCharacter!.Id, founder, region,
            map.Definition.Name.GetTranslation(p.Culture) ?? region, roads, speakers.ToArray(), p.Level, p.Culture.Name, DateTimeOffset.UtcNow, s.Sample(),
            p.SelectedCharacter.Inventory?.Items.Where(i => i.ItemSlot < 12 && (i.IsExcellent() || i.IsAncient()))
                .OrderBy(i => i.ItemSlot).Select(i => i.Definition?.Name.GetTranslation(p.Culture)).FirstOrDefault(),
            p.SelectedCharacter.CharacterClass?.Number ?? 0);
    }

    private static string MapKey(GameMapDefinition map) => $"{map.Number}:{map.Discriminator}";
    private static string Stance(int n) => (n % 3) switch { 0 => "skeptic", 1 => "keeper", _ => "pathfinder" };
}
