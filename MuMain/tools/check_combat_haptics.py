#!/usr/bin/env python3
"""Keep runtime haptic coverage synchronized with the paired server and model attack paths."""
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[2]
SERVER = ROOT / "OpenMU/src/Persistence/Initialization"
CLIENT = ROOT / "MuMain/src/source"
HAPTICS = CLIENT / "Core/Haptics"
CLASSES = [
    "DarkWizard", "DarkKnight", "FairyElf", "MagicGladiator", "DarkLord", "Summoner", "RageFighter",
    "SoulMaster", "BladeKnight", "MuseElf", "BloodySummoner", "GrandMaster", "BladeMaster",
    "HighElf", "DuelMaster", "LordEmperor", "DimensionMaster", "FistMaster",
]
EXTRA_CLIENT_ACTIONS = {25, 53, 54, 59, 75, 216, 220}


def read(path):
    return path.read_text(encoding="utf-8-sig")


def check(ok, message):
    if not ok:
        raise SystemExit(message)


BASIC_ATTACK_BASELINE = {
    "PLAYER_ATTACK_BOW",
    "PLAYER_ATTACK_CROSSBOW",
    "PLAYER_ATTACK_FIST",
    "PLAYER_ATTACK_FLY_BOW",
    "PLAYER_ATTACK_FLY_CROSSBOW",
    "PLAYER_ATTACK_RIDE_BOW",
    "PLAYER_ATTACK_RIDE_CROSSBOW",
    "PLAYER_ATTACK_RIDE_HORSE_SWORD",
    "PLAYER_ATTACK_RIDE_SCYTHE",
    "PLAYER_ATTACK_RIDE_SPEAR",
    "PLAYER_ATTACK_RIDE_SWORD",
    "PLAYER_ATTACK_RIDE_TWO_HAND_SWORD",
    "PLAYER_ATTACK_SCYTHE1",
    "PLAYER_ATTACK_SPEAR1",
    "PLAYER_ATTACK_SWORD_LEFT1",
    "PLAYER_ATTACK_SWORD_RIGHT1",
    "PLAYER_ATTACK_TWO_HAND_SWORD1",
    "PLAYER_ATTACK_TWO_HAND_SWORD_TWO",
    "PLAYER_FENRIR_ATTACK",
    "PLAYER_FENRIR_ATTACK_BOW",
    "PLAYER_FENRIR_ATTACK_CROSSBOW",
    "PLAYER_FENRIR_ATTACK_DARKLORD_SWORD",
    "PLAYER_FENRIR_ATTACK_ONE_SWORD",
    "PLAYER_FENRIR_ATTACK_SPEAR",
    "PLAYER_FENRIR_ATTACK_TWO_SWORD",
    "PLAYER_RAGE_FENRIR_ATTACK_RIGHT",
    "PLAYER_RAGE_UNI_ATTACK",
    "PLAYER_RAGE_UNI_ATTACK_ONE_RIGHT",
    "PLAYER_SKILL_WEAPON1",
}

def basic_attack_writes(source):
    begin = "// BEGIN BASIC ATTACK POSES"
    end = "// END BASIC ATTACK POSES"
    check(source.count(begin) == 1 and source.count(end) == 1, "Missing or duplicate basic-attack scope")
    _, _, from_start = source.partition(begin)
    helpers, divider, after = from_start.partition(end)
    check(bool(divider), "Unordered basic-attack scope")

    # Match definitions, not position-only appearances or commented-out calls.
    helpers = re.sub(r"/\*.*?\*/|//[^\n]*", "", helpers, flags=re.S)
    entrance = re.search(r"^void SetPlayerAttack\(CHARACTER\* c\)\n\{(.*?)^}", after, re.S | re.M)
    check(entrance is not None, "Missing real basic-attack entry")
    entry_text = re.sub(r"/\*.*?\*/|//[^\n]*", "", entrance[1], flags=re.S)
    dispatcher = "SetAvatarBasicAttackPose"
    check(re.search(rf"\b{dispatcher}\s*\(c\)\s*;", entry_text), "The combat entry lost pose dispatch")
    bodies = dict(re.findall(r"^void (Set\w+)\(CHARACTER\* c\)\n\{(.*?)^}", helpers, re.S | re.M))
    check(dispatcher in bodies, "Missing basic-attack pose dispatcher")
    mount_calls = ("SetFenrirBasicAttackPose", "SetSmallMountBasicAttackPose", "SetGroundBasicAttackPose")
    dispatched = re.findall(r"\b(Set\w+)\s*\(c\)\s*;", bodies[dispatcher])
    check(tuple(dispatched) == mount_calls, "The mount pose dispatch order changed")

    pending = [dispatcher]
    reachable = set()
    while pending:
        name = pending.pop()
        if name in reachable:
            continue
        reachable.add(name)
        pending.extend(call for call in re.findall(r"\b(Set\w+)\s*\(c\)\s*;", bodies[name]) if call in bodies)
    check(reachable == set(bodies), f"Disconnected basic-attack pose helpers: {sorted(set(bodies) - reachable)}")
    return {
        pose for name in reachable
        for pose in re.findall(r"SetAction\(&c->Object,\s*(PLAYER_[A-Z_0-9]+)", bodies[name])
    }


def check_pose_guard_negative_cases(animations):
    removed_pose = animations.replace("SetAction(&c->Object, PLAYER_FENRIR_ATTACK_DARKLORD_SWORD);", "", 1)
    check(bool(BASIC_ATTACK_BASELINE - basic_attack_writes(removed_pose)),
          "Basic attack guard masked the removal of an established pose")

    disconnected = animations.replace("SetGroundSwordAttackPose(c);", "// SetGroundSwordAttackPose(c);", 1)
    try:
        basic_attack_writes(disconnected)
    except SystemExit as error:
        check(str(error).startswith("Disconnected basic-attack pose helpers:"),
              "Disconnected pose unexpectedly failed a different check")
    else:
        check(False, "Basic attack guard accepted a disconnected pose helper")


def main():
    numbers = {name: int(value) for name, value in re.findall(
        r"^\s*(\w+)\s*=\s*(\d+)\b", read(SERVER / "Skills/SkillNumber.cs"), re.M)}
    flags = dict(re.findall(
        r"^\s*(\w+)\s*=\s*([^,]+),", read(SERVER / "CharacterClasses/CharacterClasses.cs"), re.M))

    def value(expr):
        expr = expr.replace("_", "") if expr.strip().startswith("0b") else expr.strip()
        if "|" in expr:
            result = 0
            for term in expr.split("|"):
                result |= value(term)
            return result
        if expr in flags:
            return value(flags[expr])
        return int(expr, 0)

    current_classes = dict(re.findall(
        r"^\s*(\w+)\s*=\s*(\d+)\b", read(SERVER / "CharacterClasses/CharacterClassNumber.cs"), re.M))
    check(set(current_classes) == set(CLASSES), "Playable roster changed; add haptic tones and update the mask list")

    catalog = read(SERVER / "VersionSeasonSix/SkillsInitializer.cs")
    expected = {}
    for name, arguments in re.findall(
            r'^\s*this\.CreateSkill\(SkillNumber\.(\w+),\s*"[^"]*"([^;]*?)\);', catalog, re.M):
        if "SkillType.PassiveBoost" in arguments or "CharacterClasses." not in arguments:
            continue
        allowed = arguments.split(",")[1].replace("CharacterClasses.", "")
        if allowed.strip() == "None":
            continue
        mask = value(allowed)
        expected[numbers[name]] = (name, sum(1 << i for i, cls in enumerate(CLASSES) if mask & value(cls)))

    data = read(HAPTICS / "CombatSkillScore.inc")
    rows = [(int(sid), name, int(mask, 0)) for sid, name, mask in re.findall(
        r"^MU_COMBAT_(?:SKILL|ALIAS)\((\d+),\s*(\w+),\s*(0x[0-9a-f]+)u\b", data, re.M)]
    actual = {sid: (label, mask) for sid, label, mask in rows}
    check(len(rows) == len(actual) and rows == sorted(rows), "Combat IDs are duplicated or out of order")
    check(set(actual) == set(expected) | EXTRA_CLIENT_ACTIONS,
          f"Skill coverage drift: missing={sorted(set(expected)-set(actual))}, "
          f"unexpected={sorted(set(actual)-set(expected)-EXTRA_CLIENT_ACTIONS)}")
    check(all(actual[sid] == record for sid, record in expected.items()),
          "Server skill name/roster mask drifted; update the authored coverage list")
    check(all(mask for _, mask in actual.values()), "An authored active skill has no roster mapping")

    direct = set(re.findall(r"^MU_COMBAT_SKILL\((\d+),", data, re.M))
    for sid, parent in re.findall(r"^MU_COMBAT_ALIAS\((\d+),[^,]*,[^,]*,\s*(\d+),", data, re.M):
        check(parent in direct, f"Master skill {sid} cannot find authored root {parent}")

    # Scope the check to the actual basic-attack pose helpers. Extending the
    # search to all of ZzzCharacter would admit unrelated skill animations.
    animations = read(CLIENT / "Engine/Object/ZzzCharacter.cpp")
    sent_poses = basic_attack_writes(animations)
    routed_poses = set(re.findall(r"case (PLAYER_[A-Z_0-9]+):", read(HAPTICS / "CombatScore.h")))
    check(sent_poses <= routed_poses,
          f"Normal attack gained an unmapped player animation: {sorted(sent_poses-routed_poses)}")
    check(BASIC_ATTACK_BASELINE <= sent_poses,
          f"Normal attack lost an established player animation: {sorted(BASIC_ATTACK_BASELINE-sent_poses)}")
    check_pose_guard_negative_cases(animations)
    print(f"{len(CLASSES)} roster forms; {len(expected)} configured active IDs; {len(EXTRA_CLIENT_ACTIONS)} client actions; "
          f"{len(direct)} authored roots; {len(rows)-len(direct)} master variations; {len(sent_poses)} used pose branches")


if __name__ == "__main__":
    main()
