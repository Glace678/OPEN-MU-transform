"""Internal Blender worker. The coordinator only feeds verified backup paths."""
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bpy
import bmd
from geometry import remaster_file


def run(plan):
    if bpy.app.version != (4, 3, 2):
        raise RuntimeError("Geometry requires Blender 4.3.2")
    original, output = Path(plan["original"]), Path(plan["output"])
    player = None
    records = {}
    for rel in plan["files"]:
        try:
            skel = None
            if rel.split("/")[0].casefold() == "player" and plan["skeleton"] is not None:
                if player is None:
                    player = bmd.load(original / plan["skeleton"])
                skel = player
            records[rel] = remaster_file(original / rel, output / rel, skeleton=skel)
        except Exception as exc:
            raise ValueError(f"{rel}: {exc}") from exc
    Path(plan["result"]).write_text(json.dumps(records, ensure_ascii=False, allow_nan=False), encoding="utf8")


if __name__ == "__main__":
    run(json.loads(Path(sys.argv[sys.argv.index("--") + 1]).read_text(encoding="utf8")))
