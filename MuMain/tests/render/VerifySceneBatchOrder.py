"""Expand scene groups back into scalar calls and compare the entire map/asset routine against its local git baseline."""
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/code-health"))
from check_readability import CODE_TOKEN

SCENE = Path("MuMain/src/source/Engine/Object/ZzzOpenData.cpp")
GROUPS = Path("MuMain/src/source/Data/DataHandler/SceneTextureGroups.cpp")
GROUP = re.compile(r"void (Load\w+Group)\(\)\s*\{\s*LoadSceneBitmapRun\(\{(.*?)\}\);\s*\}", re.S)


def tokens(text):
    text = re.sub(r"::\s*LoadBitmap\s*\(", "LoadBitmap(", text)
    return [match[0] for match in CODE_TOKEN.finditer(text) if match.lastgroup != "comment"]


def expand(group_file, scene_file):
    groups = {}
    count = 0
    for name, body in GROUP.findall(group_file):
        entries = re.findall(r'^\s*\{(L".*?)\},?\s*$', body, re.M)
        if not entries or name in groups:
            raise ValueError(f"cannot expand group {name}")
        groups[name] = "\n".join(f"LoadBitmap({entry});" for entry in entries)
        count += len(entries)
    invoked = re.findall(r"SceneTextures::(Load\w+Group)\(\);", scene_file)
    if len(invoked) != len(groups) or set(invoked) != set(groups):
        raise ValueError("group definitions and original invocation points differ")
    return re.sub(r"SceneTextures::(Load\w+Group)\(\);", lambda m: groups[m[1]], scene_file), len(groups), count


def main():
    base = sys.argv[1] if len(sys.argv) == 2 else "cb65f76ad59c47741dd18359922d5280e019091c"
    original = subprocess.check_output(["git", "show", f"{base}:{SCENE.as_posix()}"], cwd=ROOT).decode("utf-8-sig")
    scene = (ROOT / SCENE).read_text(encoding="utf-8").replace('#include "Data/DataHandler/SceneTextureGroups.h"', "", 1)
    expanded, groups, calls = expand((ROOT / GROUPS).read_text(encoding="utf-8"), scene)
    if tokens(original) != tokens(expanded):
        raise ValueError("file tokens, texture arguments, registration order, or surrounding side effects differ")
    print(f"{groups} scene groups, {calls} scalar requests; arguments and all surrounding source tokens match")


if __name__ == "__main__":
    main()
