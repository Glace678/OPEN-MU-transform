"""Blender CPU wrapper for A/B standard measurement fixtures only."""

from __future__ import annotations

import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import compare_blender
import compare
import bpy

# Render all production lighting, camera spacing, materials, masks and gates.
# Monitoring-sized output keeps CTest fast without bypassing the capture path.
payload = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
percentage = json.loads(payload.read_text()).get("resolution_percentage", 50)
if percentage not in (50, 100):
    raise ValueError(f"Unexpected A/B capture scale {percentage}")
configure = compare_blender.configure


def smaller(scene: bpy.types.Scene) -> None:
    configure(scene)
    scene.render.resolution_percentage = percentage


compare_blender.configure = smaller
compare_blender.main()
out = payload.parent
records = json.loads((out / "comparison.json").read_text())
compare.write_index(out, records, pilot=False)
index = out / "index.html"
index.write_text(
    index.read_text().replace(
        "Faithful HD asset comparison",
        f"TEST FIXTURE A/B: native HD contract comparison ({1920 * percentage // 100}×{1080 * percentage // 100})",
    )
)
