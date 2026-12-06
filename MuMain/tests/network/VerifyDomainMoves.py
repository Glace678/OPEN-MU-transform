"""Check the moved game-action bodies against a baseline already present in this checkout. Does not open sockets."""
from collections import Counter
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/code-health"))
import check_readability as reader  # reuse the repository's C++ source lexer, not a changed gate

NETWORK = Path("MuMain/src/source/Network/Server")
DOMAINS = (
    "AuthAndCharacterPackets", "ViewportAndMovementPackets", "CombatActionPackets", "SkillVisualPackets",
    "ProgressionAndDeathPackets", "InventoryAndTradePackets", "PartyAndSocialPackets", "QuestAndMapEventPackets",
    "PetAndShopPackets", "BuffStatePackets", "PacketCombatFeedback",
)


def bodies(source):
    lines = source.splitlines()
    for span in reader.cpp_functions(reader.cpp_tokens(source)[0]):
        text = "\n".join(lines[span.first - 1:span.last])
        start = text.index("{")
        name = re.search(r"(\w+)\s*\(", text[:start])
        if name:
            # Keep literals, constant values, conditional feature directives, API calls and their order.
            tokens = tuple(m[0] for m in reader.CODE_TOKEN.finditer(text[start:]) if m.lastgroup != "comment")
            yield (name.group(1), tokens), span


def main():
    base = sys.argv[1] if len(sys.argv) == 2 else "cb65f76ad59c47741dd18359922d5280e019091c"
    ref = subprocess.check_output(["git", "show", f"{base}:{NETWORK.as_posix()}/WSclient.cpp"], cwd=ROOT)
    old = Counter(key for key, _ in bodies(ref.decode("utf-8-sig")))
    checked = longest = deepest = 0
    for domain in DOMAINS:
        for key, span in bodies((ROOT / NETWORK / f"{domain}.cpp").read_text(encoding="utf-8")):
            if not old[key]:
                raise ValueError(f"{domain}: {key[0]} does not match its original game-action body")
            old[key] -= 1
            checked += 1
            longest = max(longest, span.length)
            deepest = max(deepest, span.depth)
    if not checked or longest > 80 or deepest > 3:
        raise ValueError(f"unexpected shape: {checked} functions, max {longest} lines/{deepest} control levels")
    print(f"{checked} unchanged action bodies across {len(DOMAINS)} domains; max {longest} lines/{deepest} levels")


if __name__ == "__main__":
    main()
