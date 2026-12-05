"""Blender CPU wrapper for A/B standard measurement fixtures only."""
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import compare_blender
import compare

# Render all production lighting, camera spacing, materials, masks and gates.
# Monitoring-sized output keeps CTest fast without bypassing the capture path.
configure = compare_blender.configure


def smaller(scene):
    configure(scene)
    scene.render.resolution_percentage = 50


compare_blender.configure = smaller
compare_blender.main()
out = Path(sys.argv[sys.argv.index("--") + 1]).resolve().parent
records = json.loads((out / "comparison.json").read_text())
compare.write_index(out, records, pilot=False)
index = out / "index.html"
index.write_text(index.read_text().replace("Faithful HD asset comparison",
                                           "TEST FIXTURE A/B: native HD contract comparison"))
