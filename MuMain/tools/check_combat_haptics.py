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

    # The basic pose table must be updated if SetPlayerAttack chooses a new
    # player attack animation. For +N groups the explicit variants are
    # additionally exercised by the C++ signature/pose tests.
    animations = read(CLIENT / "Engine/Object/ZzzCharacter.cpp").split("void SetPlayerAttack(CHARACTER* c)", 1)[1]
    animations = animations.split("\nvoid ", 1)[0]
    sent_poses = set(re.findall(r"SetAction\(&c->Object,\s*(PLAYER_[A-Z_0-9]+)", animations))
    routed_poses = set(re.findall(r"case (PLAYER_[A-Z_0-9]+):", read(HAPTICS / "CombatScore.h")))
    check(bool(sent_poses) and sent_poses <= routed_poses,
          f"Normal attack gained an unmapped player animation: {sorted(sent_poses-routed_poses)}")
    print(f"{len(CLASSES)} roster forms; {len(expected)} configured active IDs; {len(EXTRA_CLIENT_ACTIONS)} client actions; "
          f"{len(direct)} authored roots; {len(rows)-len(direct)} master variations; {len(sent_poses)} used pose branches")


if __name__ == "__main__":
    main()
