"""Reproduce source UV-island coverage with Blender Cycles' actual EMIT bake.

Usage: blender -b -t 2 --factory-startup --python-exit-code 1 \
 --python tools/hd-remaster/overhaul/blender_uv_bake.py -- \
 --data private/original/Data --plan private/sources/plan.json \
 --out private/evidence/blender-uv-bake.json --key npc-smith
"""

from __future__ import annotations

from collections.abc import Sequence

import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bpy
import numpy as np
import bake
import textures
import uv


def _blender_mask(faces, size):
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    w, h = size
    vertices = []
    triangles = []
    # Use flat temporary triangles with disjoint geometry; only unchanged
    # original BMD texture loops determine their destination texels.
    for i, face in enumerate(faces):
        offset = len(vertices)
        x, y = float(i % 128) * 2.0, float(i // 128) * 2.0
        vertices.extend(((x, y, 0), (x + 1.0, y, 0), (x + 1.0, y + 1.0, 0), (x, y + 1.0, 0))[: len(face)])
        triangles.append(tuple(range(offset, offset + len(face))))
    mesh = bpy.data.meshes.new("Source BMD UV contract")
    mesh.from_pydata(vertices, [], triangles)
    m = bpy.data.objects.new("Source BMD UV contract", mesh)
    bpy.context.collection.objects.link(m)
    layer = mesh.uv_layers.new(name="Native")
    for poly, face in zip(mesh.polygons, faces):
        for loop, (u, v) in zip(poly.loop_indices, face):
            layer.data[loop].uv = (u, 1 - v)  # packed native scanline convention

    image = bpy.data.images.new("Diagnostic UV coverage", width=w, height=h, alpha=False, float_buffer=True)
    material = bpy.data.materials.new("White evidence on sampled UVs")
    mesh.materials.append(material)
    material.use_nodes = True
    nodes = material.node_tree.nodes
    nodes.clear()
    n = nodes.new("ShaderNodeTexImage")
    n.image = image
    n.select = True
    nodes.active = n
    emit = nodes.new("ShaderNodeEmission")
    emit.inputs[0].default_value = (1, 1, 1, 1)
    output = nodes.new("ShaderNodeOutputMaterial")
    material.node_tree.links.new(emit.outputs[0], output.inputs["Surface"])
    bpy.context.view_layer.objects.active = m
    m.select_set(True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 1
    bpy.ops.object.bake(type="EMIT", margin=0, use_clear=True, uv_layer="Native")
    pixels = np.zeros(w * h * 4, dtype=np.float32)
    image.pixels.foreach_get(pixels)
    result = np.flipud(pixels.reshape(h, w, 4)[:, :, 0]) > 0.5
    bpy.data.objects.remove(m, do_unlink=True)
    bpy.data.meshes.remove(mesh)
    bpy.data.materials.remove(material)
    bpy.data.images.remove(image)
    return result


def main(argv: Sequence[str]) -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--data", type=Path, required=True)
    ap.add_argument("--plan", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--key", action="append", required=True)
    args = ap.parse_args(argv)
    if tuple(bpy.app.version) != (4, 3, 2):
        raise ValueError(f"Blender 4.3.2 needed, got {bpy.app.version_string}")
    plan = bake._plan(args.data, args.plan, False)
    picks = [plan[k] for k in args.key]
    targets = {v["path"].casefold() for v in picks}
    routes, scan = uv.collect(args.data, targets)
    report = {
        "blender": bpy.app.version_string,
        "engine": "Cycles CPU EMIT bake",
        "uv_source": "unchanged BMD texture loops",
        "parser": scan,
        "rows": [],
    }
    for item in picks:
        rel = item["path"]
        record = routes.get(rel.casefold())
        if not record or not record.faces or record.uncertain:
            raise ValueError(f"no production UV route for {rel}")
        additive, tile = bake._material_policy(item, rel, record)
        source = textures.decode(args.data / rel)
        pw, ph = uv.pot(source.size)
        faces = [list(poly) for f in record.faces for poly in uv._copies(f, tile)]
        native = _blender_mask(faces, (pw, ph))[: source.height, : source.width]
        guard = uv.mask(record, source.size, repeat=tile)
        occupied = int(guard.sum())
        missing = int(np.count_nonzero(guard & ~native))
        row = {
            "path": rel,
            "source_size": list(source.size),
            "bake_size": [pw, ph],
            "sampled_uv_texels": int(native.sum()),
            "guarded_interior_texels": occupied,
            "outside_blender_coverage": missing,
            "source_users": len(record.users),
            "contract_pass": occupied > 0 and missing == 0,
        }
        report["rows"].append(row)
        print(json.dumps(row), flush=True)
    textures._atomic_write(args.out, (json.dumps(report, indent=2) + "\n").encode())
    if not all(row["contract_pass"] for row in report["rows"]):
        raise ValueError("Blender/Cycles and native inset mask mismatch")


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1 :])
