"""Independently decode the final source/output trees. No generation or Blender import."""

from __future__ import annotations
from collections.abc import Sequence

import argparse
from collections import Counter
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
import math
from pathlib import Path
import sys
import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]
import bmd
from surface import read_source
from catalog import sha


def matrix_bounds(mesh: bmd.Mesh, pal: Sequence[bmd.Matrix]) -> tuple[np.ndarray, np.ndarray] | None:
    used = sorted({i for f in mesh.faces for i in f.vertices})
    if not used:
        return None
    co = np.array([mesh.vertices[j].position for j in used], dtype=np.float64)
    nodes = np.array([mesh.vertices[j].node for j in used])
    transforms = np.array(pal, dtype=np.float64)[nodes]
    coords = np.einsum('nij,nj->ni', transforms[:, :, :3], co) + transforms[:, :, 3]
    return (coords.min(0), coords.max(0))


def validate_mesh(a: bmd.Mesh, b: bmd.Mesh, pal: Sequence[bmd.Matrix]) -> float:
    if a.texture_name != b.texture_name or a.texture != b.texture:
        raise ValueError("material slot transfer")
    if (
        a.vertices != b.vertices[: len(a.vertices)]
        or a.uvs != b.uvs[: len(a.uvs)]
        or a.normals != b.normals[: len(a.normals)]
    ):
        raise ValueError("source perimeter, original rigid bindings or UV control net changed")
    if any(n.node != b.vertices[n.bind_vertex].node for n in b.normals[len(a.normals) :]):
        raise ValueError("new normal in different local space from bound point")
    if any(f.polygon != 3 for f in b.faces):
        raise ValueError("non-triangle output")
    if b.uvs and a.uvs:
        a_uv = np.array(a.uvs)
        b_uv = np.array(b.uvs)
        if np.any(b_uv.min(0) < a_uv.min(0) - 1e-5) or np.any(b_uv.max(0) > a_uv.max(0) + 1e-5):
            raise ValueError("UV left authored envelope")
    old = matrix_bounds(a, pal)
    new = matrix_bounds(b, pal)
    if old is None:
        return 0.0
    diag = np.linalg.norm(old[1] - old[0])
    drift = float(max(np.abs(old[0] - new[0]).max(), np.abs(old[1] - new[1]).max()) / max(0.01, diag))
    if drift > 0.021:
        raise ValueError(f"rest-space AABB drift {drift:.5f}")
    return drift


def setup(src: Path, out: Path, rig: Path) -> None:
    global SRC, OUT, PLAYER
    SRC, OUT = Path(src), Path(out)
    PLAYER = bmd.load(SRC / rig)


def validate(job: tuple) -> dict:
    path, kind, bind, expect = job
    p = SRC / path
    q = OUT / path
    if not q.is_file():
        raise ValueError("missing output " + path)
    raw = q.read_bytes()
    if sha(raw) != expect:
        raise ValueError("output no longer matches journal " + path)
    if kind == "model":
        a, b = bmd.load(p), bmd.decode(raw)
        if (
            a.skeleton_bytes != b.skeleton_bytes
            or a.actions != b.actions
            or a.bones != b.bones
            or a.version != b.version
            or a.file_trailer != b.file_trailer
            or a.name != b.name
            or len(a.meshes) != len(b.meshes)
        ):
            raise ValueError("skeleton/action/slot metadata " + path)
        pal = bmd.pose(PLAYER if bind else a)
        drift = max((validate_mesh(m, n, pal) for m, n in zip(a.meshes, b.meshes)), default=0)
        return {
            "kind": kind,
            "path": path,
            "rest_aabb_drift_ratio": drift,
            "actions": len(a.actions),
            "source_keys": sum(x.key_count for x in a.actions),
            "bones": len(a.bones),
            "rig_payload_identical": True,
            "native_slot_count": len(a.meshes),
            "source_uv_wrap_preserved": True,
        }
    im = read_source(q)
    src = read_source(p)
    if im.mode != src.mode or im.width * src.height != im.height * src.width or im.width < src.width:
        raise ValueError("aspect/channel/POT contract " + path)
    rgba = im.mode == "RGBA"
    if rgba:
        truth = src.convert("RGBa").resize(im.size, Image.Resampling.LANCZOS).getchannel("a")
        if not np.array_equal(np.asarray(truth), np.asarray(im.getchannel("A"))):
            raise ValueError("alpha mask drift " + path)
    return {"kind": kind, "path": path, "before": src.size, "after": im.size, "channels": len(im.getbands())}


def run(src: Path, out: Path, log: Path, jobs: int) -> dict:
    cat = json.loads((out / "source.json").read_text())
    models = [json.loads(l) for p in out.glob("mesh-*.jsonl") for l in p.read_text().splitlines()]
    ts = [json.loads(l) for l in (out / "textures.jsonl").read_text().splitlines()]
    todo = [(r["path"], "model", r["external_player_palette"], r["output_sha256"]) for r in models]
    todo += [(r["path"], "texture", False, r["sha256"]) for r in ts]
    expected = {k for k, v in cat.items() if v["kind"] == "texture" or v.get("slots")}
    actual = {i[0] for i in todo}
    if len(actual) != len(todo) or actual != expected:
        raise ValueError("coverage gap or duplicate entries")
    rig = next(k for k in cat if k.casefold() == "player/player.bmd")
    preserved = []
    for rel, row in cat.items():
        if row["kind"] not in ("skeleton-only", "skeleton-source-exception", "item-table"):
            continue
        expected = row["sha256"]
        if sha((src / rel).read_bytes()) != expected or sha((out / "Data" / rel).read_bytes()) != expected:
            raise ValueError("untouched skeleton/table changed: " + rel)
        preserved.append(rel)
    seen = Counter()
    worst = 0.0
    with log.open("w") as f, ProcessPoolExecutor(
        max_workers=jobs, initializer=setup, initargs=(src, out / "Data", rig)
    ) as pool:
        for result in pool.map(validate, todo, chunksize=4):
            seen[result["kind"]] += 1
            worst = max(worst, result.get("rest_aabb_drift_ratio", 0))
            f.write(json.dumps(result, separators=(",", ":")) + "\n")
    summary = {
        "checked": dict(seen),
        "unchanged_non_mesh_binaries": preserved,
        "maximum_rest_aabb_drift_ratio": worst,
        "skeleton_only": sum(k["kind"] == "skeleton-only" for k in cat.values()),
        "source_exceptions": {
            p: r.get("reason", r["kind"])
            for p, r in cat.items()
            if r["kind"] in ("skeleton-source-exception", "item-table")
        },
    }
    log.with_suffix(".json").write_text(json.dumps(summary, indent=2) + "\n")
    return summary


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for n in ("data", "run", "log"):
        p.add_argument("--" + n, type=Path, required=True)
    p.add_argument("--jobs", type=int, default=2)
    a = p.parse_args()
    print(run(a.data, a.run, a.log, a.jobs))
