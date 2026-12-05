"""Run a verified backup-path geometry plan under Blender.
Entry: run validates the Blender version and consumes one GeometryPlan.
geometry.remaster_file owns model validation and writes only new output files.
A worker reuses at most one original Player skeleton within its plan.
The result JSON is written only after every listed asset has been processed.
"""

import json
from pathlib import Path
import sys
from typing import TypedDict

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bpy
import bmd
from geometry import remaster_file


class GeometryPlan(TypedDict):
    original: str
    output: str
    files: list[str]
    skeleton: str | None
    result: str


def run(plan: GeometryPlan) -> None:
    if bpy.app.version != (4, 3, 2):
        raise RuntimeError("Geometry requires Blender 4.3.2")
    original = Path(plan["original"])
    output = Path(plan["output"])
    shared_skeleton = plan["skeleton"]
    player = None
    records = {}
    for rel in plan["files"]:
        try:
            skeleton = None
            is_player_part = rel.split("/", 1)[0].casefold() == "player"
            if is_player_part and shared_skeleton is not None:
                if player is None:
                    player = bmd.load(original / shared_skeleton)
                skeleton = player
            records[rel] = remaster_file(original / rel, output / rel, skeleton=skeleton)
        except Exception as exc:
            raise ValueError(f"{rel}: {exc}") from exc
    Path(plan["result"]).write_text(json.dumps(records, ensure_ascii=False, allow_nan=False), encoding="utf8")


if __name__ == "__main__":
    run(json.loads(Path(sys.argv[sys.argv.index("--") + 1]).read_text(encoding="utf8")))
