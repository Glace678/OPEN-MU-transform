"""Replay every finite source animation key on each unique rig, including Player's shared palette."""

from __future__ import annotations

import argparse
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
from pathlib import Path
import sys
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import bmd


def audit(job: tuple[Path, str, str]) -> dict:
    data, rel, identity = job
    model = bmd.load(data / rel)
    if hashlib.sha256(model.skeleton_bytes).hexdigest() != identity:
        raise ValueError("source rig changed: " + rel)
    key_total = matrix_total = 0
    worst = 0.0
    for a, action in enumerate(model.actions):
        for f in range(action.key_count):
            palette = np.asarray(bmd.pose(model, a, f)[: len(model.bones)], dtype=np.float64)
            if palette.size:
                worst = max(worst, _check_palette_rotation(palette, rel, a, f))
            key_total += 1
            matrix_total += len(palette)
    return {
        "representative": rel,
        "skeleton_sha256": identity,
        "bones": len(model.bones),
        "actions": len(model.actions),
        "keys": key_total,
        "bone_transforms": matrix_total,
        "max_determinant_error": worst,
    }


def _check_palette_rotation(palette: np.ndarray, rel: str, a: int, f: int) -> float:
    rotations = palette[:, :, :3]
    if not np.isfinite(palette).all():
        raise ValueError(f"{rel} non-finite A{a} F{f}")
    delta = float(np.max(np.abs(np.linalg.det(rotations) - 1)))
    if delta > 1e-6:
        raise ValueError(f"{rel} invalid rotation A{a} F{f}")
    return delta


def run(data: Path, catalog: Path, log: Path, jobs: int) -> dict:
    inventory = json.loads(catalog.read_text())
    rigs = {}
    for path, row in inventory.items():
        if row.get("skeleton"):
            rigs.setdefault(row["skeleton"], path)
    todo = [(data, p, h) for h, p in rigs.items()]
    keys = mats = count = actions = 0
    maximum = 0.0
    with log.open("w") as f, ProcessPoolExecutor(max_workers=jobs) as pool:
        for r in pool.map(audit, todo, chunksize=8):
            keys += r["keys"]
            mats += r["bone_transforms"]
            actions += r["actions"]
            count += 1
            maximum = max(maximum, r["max_determinant_error"])
            f.write(json.dumps(r, separators=(",", ":")) + "\n")
    summary = {
        "unique_finite_rigs": count,
        "action_tracks": actions,
        "sampled_keys": keys,
        "bone_transforms": mats,
        "largest_determinant_error": maximum,
        "scope": "Source palette; output skeleton/action payload equality verified separately.",
    }
    log.with_suffix(".json").write_text(json.dumps(summary, indent=2) + "\n")
    return summary


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for flag in ("data", "catalog", "log"):
        p.add_argument("--" + flag, type=Path, required=True)
    p.add_argument("--jobs", type=int, default=2)
    a = p.parse_args()
    print(run(a.data, a.catalog, a.log, a.jobs))
