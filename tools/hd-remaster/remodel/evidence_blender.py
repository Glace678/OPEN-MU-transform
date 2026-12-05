"""Render the actual BMD surfaces from a JSON sampling plan, not an illustration.
Blender 4.3.2 background entry: --python-exit-code 1 --python THIS -- PLAN.
Each eye gets the same fixed camera, exposure, lights and source-derived framing.
"""

from __future__ import annotations

import json
import math
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import bpy
from mathutils import Matrix, Vector
import bmd
import compare_blender as base
from compare import resolve_path


def render(plan: dict, spec: dict, temp: Path) -> list[int]:
    base.clear()
    scene = bpy.context.scene
    base.configure(scene)
    width, height = plan.get("size", [960, 1080])
    scene.render.resolution_x, scene.render.resolution_y = width, height
    scene.cycles.samples = plan.get("samples", 8)
    scene.cycles.max_bounces = 3
    scene.cycles.transparent_max_bounces = 8
    scene.render.threads_mode = "FIXED"
    scene.render.threads = plan.get("threads", 4)
    angle = math.radians(spec.get("azimuth", 15))
    elev = math.radians(spec.get("elevation", 5))
    direction = Vector((math.sin(angle) * math.cos(elev), -math.cos(angle) * math.cos(elev), math.sin(elev)))
    q = (-direction).to_track_quat("-Z", "Y")
    right, up = q @ Vector((1, 0, 0)), q @ Vector((0, 1, 0))
    output = Path(plan["output"]).resolve()
    output.mkdir(exist_ok=True, parents=True)
    counts = []
    lights = [(-0.42, -0.8, 1, 2.4), (0.7, -0.3, 0.4, 0.9), (0, 0.9, 0.9, 1.6)]
    for idx, (x, y, z, power) in enumerate(lights):
        light = bpy.data.lights.new(f"studio-{idx}", "SUN")
        light.energy = power
        light.angle = 0.23
        ob = bpy.data.objects.new(light.name, light)
        scene.collection.objects.link(ob)
        ob.rotation_euler = (-Vector((x, y, z))).to_track_quat("-Z", "Y").to_euler()
    cam = bpy.data.objects.new("locked-ortho", bpy.data.cameras.new("paired"))
    scene.collection.objects.link(cam)
    cam.rotation_mode = "QUATERNION"
    cam.rotation_quaternion = q
    cam.data.type = "ORTHO"
    scene.camera = cam
    for side, root in plan["roots"].items():
        root = Path(root).resolve()
        coll = bpy.data.collections.new(side)
        scene.collection.children.link(coll)
        objs = _instantiate_assemblies(root, spec, temp, coll)
        if spec.get("clay", False):
            clay = bpy.data.materials.new("untextured-control")
            clay.use_nodes = True
            shader = clay.node_tree.nodes.get("Principled BSDF")
            shader.inputs["Base Color"].default_value = (0.34, 0.36, 0.40, 1)
            shader.inputs["Roughness"].default_value = 0.64
            for ob in objs:
                ob.data.materials.clear()
                ob.data.materials.append(clay)
        bpy.context.view_layer.update()
        if side == "original":
            pts = [o.matrix_world @ v.co for o in objs for v in o.data.vertices]
            if not pts:
                raise ValueError("No visible geometry: " + spec["id"])
            axes = (right, up, direction)
            lo = [min(v.dot(a) for v in pts) for a in axes]
            hi = [max(v.dot(a) for v in pts) for a in axes]
            center = sum((a * ((l + h) * 0.5) for a, l, h in zip(axes, lo, hi)), Vector())
            span = max(max(h - l for l, h in zip(lo, hi)), 1.0)
            # Blender ortho_scale denotes the longer sensor dimension with AUTO fit.
            cam.data.sensor_fit = "HORIZONTAL"
            cam.data.ortho_scale = max(hi[0] - lo[0], (hi[1] - lo[1]) * width / height, 0.01) * 1.1
            cam.data.clip_start = 0.0001 * span
            cam.data.clip_end = 15 * span
            cam.location = center + direction * span * 4
        counts.append(sum(len(o.data.polygons) for o in objs))
        out = output / f"{spec['id']}-{side}.png"
        scene.render.filepath = str(out)
        bpy.ops.render.render(write_still=True)
        if not out.is_file():
            raise RuntimeError(out)
        coll.hide_render = True
    return counts


def _instantiate_assemblies(
    root: Path,
    spec: dict,
    temp: Path,
    coll: bpy.types.Collection,
) -> list[bpy.types.Object]:
    objs = []
    for item in spec["assemblies"]:
        source = base.load_sample(root, item)
        key = tuple(item.get("pose", [0, 0]))
        parts = base.instantiate(source, key, temp, coll, {})
        if "link" in item:
            link = item["link"]
            # Standard hero weapon owner palette with configurable native link transform.
            sk = bmd.load(resolve_path(root, link["skeleton"]))
            bone = bmd.pose(sk, *link["pose"])[link["bone"]]
            bone = Matrix([*bone, (0, 0, 0, 1)])
            local = Matrix(link["matrix"])
            for ob in parts:
                ob.matrix_world = bone @ local @ ob.matrix_world
        objs.extend(parts)
    return objs


def main() -> None:
    plan = json.loads(Path(sys.argv[sys.argv.index("--") + 1]).read_text())
    if list(plan["roots"])[0] != "original":
        raise ValueError("Frame from original first")
    if tuple(bpy.app.version) != (4, 3, 2):
        raise RuntimeError("Blender 4.3.2 required")
    output = Path(plan["output"])
    output.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=output) as td:
        result = {s["id"]: render(plan, s, Path(td)) for s in plan["shots"]}
    (output / "render-counts.json").write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    main()
