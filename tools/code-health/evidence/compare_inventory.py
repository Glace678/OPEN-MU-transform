"""Compile real before/after inventory functions into one deterministic Debian C++ differential oracle.

Run after configuring MuMain with CMAKE_EXPORT_COMPILE_COMMANDS=ON, using its compiler environment.
The reference revision stays fixed; the candidate is always read from the current working tree.
Temporary include files keep the two implementations and their shared fixture in separate namespaces.
The checks do not start the game, send packets, or require the licensed asset pack.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
INVENTORY = Path("MuMain/src/source/Engine/Object/ZzzInventory.cpp")
REFERENCE = "8f59bc5cc600212526acb2a0ca1bca0f4d9cecea"
BEFORE = ("CompareItem", "CaculateFreeTicketLevel", "ComputeItemInfo")
AFTER = (
    "CompareInventoryValue", "LastInventoryImprovement", "CompareItem", "TicketTier", "CaculateFreeTicketLevel",
    "ItemHelpLevelBonus", "ItemHelpEnergyRequirement", "ItemHelpPhysicalRequirement", "FillHelpCombatColumns",
    "FillHelpRequirementColumns", "ComputeItemInfo", "BuildOrganizationMarkPalette",
)


def reference_file(path: Path) -> str:
    """Read a tracked UTF-8 source at the immutable reference revision."""
    raw = subprocess.check_output(["git", "show", f"{REFERENCE}:{path.as_posix()}"], cwd=ROOT)
    return raw.decode("utf-8-sig")


def definition(source: str, name: str) -> str:
    """Extract one complete top-level project-style definition, rejecting missing/ambiguous matches."""
    pattern = rf"^[\w:*& \t]+\b{re.escape(name)}\([^;{{}}]*?\)\s*\n\{{.*?^\}}"
    matches = re.findall(pattern, source, flags=re.MULTILINE | re.DOTALL)
    if len(matches) != 1:
        raise ValueError(f"expected one definition of {name}, found {len(matches)}")
    return matches[0]


def prepare_sources(work: Path) -> None:
    """Write complete original and candidate functions; only the original palette loop requires a narrow wrapper."""
    before = reference_file(INVENTORY)
    current = (ROOT / INVENTORY).read_text(encoding="utf-8-sig")
    common = reference_file(INVENTORY.with_name("ZzzInfomation.cpp"))
    (work / "InventoryShared.inc").write_text(definition(common, "IsCepterItem"), encoding="utf-8")
    guild = definition(before, "CreateGuildMark")
    palette = guild[guild.index("    for (int i = 0; i < 16; i++)"):guild.index("    BYTE* MarkBuffer")]
    original = [definition(before, name) for name in BEFORE]
    original.append("void BuildMark(unsigned alpha)\n{\n" + palette + "}\n")
    (work / "InventoryBefore.inc").write_text("\n".join(original), encoding="utf-8")
    start = current.index("struct InventoryImprovement\n{")
    end = current.index("\n};", start) + len("\n};")
    candidate = [current[start:end], *(definition(current, name) for name in AFTER)]
    (work / "InventoryAfter.inc").write_text("\n".join(candidate), encoding="utf-8")


def compile_fixture(database: Path, work: Path) -> Path:
    """Reuse the normal Linux client TU's includes, C++ standard, defines and ABI options."""
    entries = json.loads(database.read_text(encoding="utf-8"))
    target = next(row for row in entries if Path(row["file"]).resolve() == (ROOT / INVENTORY).resolve())
    arguments = target.get("arguments") or shlex.split(target["command"])
    retained: list[str] = []
    skip_output = False
    for value in arguments:
        if skip_output:
            skip_output = False
        elif value == "-o":
            skip_output = True
        elif value != "-c" and Path(value) != Path(target["file"]):
            retained.append(value)
    output = work / "inventory-rule-oracle"
    command = [*retained, "-I", str(work), str(HERE / "InventoryRuleOracle.cpp"), "-o", str(output)]
    subprocess.run(command, cwd=target["directory"], check=True)
    return output


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compile_commands", type=Path, help="Linux MuMain compile_commands.json")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="mu-inventory-rules-") as temporary:
        work = Path(temporary)
        prepare_sources(work)
        executable = compile_fixture(args.compile_commands.resolve(), work)
        subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    main()
