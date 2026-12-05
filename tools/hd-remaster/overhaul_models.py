"""Run the conservative Blender 4.3.2 BMD refiner on approved full-art routes.

Geometry is deterministic (not generated). Procedural/unknown Item and world
models do not opt in merely because the editor can parse their geometry.
"""

from __future__ import annotations

from collections.abc import Sequence

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import csv
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import overhaul_package as pack

RIG = "player/player.bmd"
RIGID_ITEM = re.compile(r"(?:axe|bow|crossbow|gem|jewel|mace|scepter|shield|spear|staff|stick|sword)_?[0-9]+")
FIELDS = (
    "path",
    "domain",
    "status",
    "source_sha256",
    "output_sha256",
    "triangles_before",
    "triangles_after",
    "split_edges",
    "animation_keys_verified",
    "max_world_delta_bound",
    "external_skeleton",
    "reason",
)


def allow(key: str) -> bool:
    domain, _, asset = key.partition("/")
    if key == RIG:
        return False  # hundreds of modular assets are bound to these exact bytes
    return domain in ("player", "npc", "monster") or (
        domain == "item" and bool(RIGID_ITEM.fullmatch(Path(asset).stem))
    )


def _worker(plan_path: Path) -> None:
    import bpy
    import bmd
    from geometry import remaster_file

    if bpy.app.version != (4, 3, 2):
        raise RuntimeError(f"Blender 4.3.2 required; found {bpy.app.version_string}")
    plan = json.loads(plan_path.read_text(encoding="utf-8"))
    source = Path(plan["data"])
    dest = Path(plan["output"])
    rig = bmd.load(source / plan["rig"]) if plan["rig"] else None
    with Path(plan["result"]).open("x", encoding="utf-8") as report:
        for rel in plan["routes"]:
            key = pack.route(rel)
            p, out = source / rel, dest / rel
            row = {"path": rel, "domain": key.split("/")[0], "source_sha256": pack.digest_file(p)}
            try:
                out.parent.mkdir(parents=True, exist_ok=True)
                stats = remaster_file(
                    p, out, skeleton=rig if key.startswith("player/") else None, max_triangle_growth_factor=2
                )
                before = stats["triangle_equivalents_before"]
                after = stats["triangles_after"]
                splits = sum(m["split_edges"] for m in stats["meshes"])
                if (
                    after > 2 * before
                    or stats["preexisting_shadow_budget_overage"]
                    or out.stat().st_size > pack.LIMITS[0]
                    or out.stat().st_size > p.stat().st_size * 3 + 2048
                ):
                    raise ValueError("BMD exceeds growth or CPU shadow budget")
                row.update(
                    triangles_before=before,
                    triangles_after=after,
                    split_edges=splits,
                    animation_keys_verified=stats["animation_keys_verified"],
                    max_world_delta_bound=stats["max_world_delta_bound"],
                    external_skeleton=stats["external_skeleton"],
                )
                if not splits:
                    out.unlink()
                    row.update(status="preserved", reason="no safe geometric refinement")
                else:
                    row.update(status="refined", output_sha256=pack.digest_file(out))
            except (OSError, ValueError, OverflowError, RuntimeError) as exc:
                out.unlink(missing_ok=True)
                row.update(status="preserved", reason=str(exc)[:300])
            report.write(json.dumps(row, sort_keys=True, ensure_ascii=False, allow_nan=False) + "\n")
            report.flush()


def build(
    data: Path,
    output: Path,
    evidence: Path,
    *,
    blender: str,
    jobs: int,
    overrides: Sequence[str] = (),
    limit: int | None = None,
) -> dict:
    data = pack.checked_path(data, directory=True)
    output = pack.fresh_directory(output)
    evidence = pack.checked_path(evidence, directory=True)
    pack.independent(output, data, evidence)
    if not 1 <= jobs <= 4 or limit is not None and not 1 <= limit <= pack.MAX_RECORDS:
        raise ValueError("invalid Blender worker or model count")
    models = {k: p.relative_to(data).as_posix() for k, p in pack.asset_index(data).items() if k.endswith(".bmd")}
    manual = {pack.route(k) for k in overrides}
    if RIG in manual or not manual <= models.keys():
        raise ValueError("manual entries must exist and cannot include the shared rig")
    selected = [k for k in sorted(models) if k in manual or allow(k)]
    excluded = set(models) - set(selected)
    omitted = [] if limit is None else selected[limit:]
    if limit is not None:
        selected = selected[:limit]
    if not selected:
        raise ValueError("no approved BMD geometry routes")
    with tempfile.TemporaryDirectory(prefix=".v2-geometry-", dir=output.parent) as stage_root:
        stage = Path(stage_root)
        tree = stage / "tree"
        tree.mkdir()
        rows = _run_geometry_workers(blender, jobs, data, stage, tree, models, selected)
        if len(rows) != len(selected) or {pack.route(r["path"]) for r in rows} != set(selected):
            raise ValueError("Blender reports do not match the approved worklist")
        for key in sorted(excluded | set(omitted)):
            rows.append(
                {
                    "path": models[key],
                    "domain": key.split("/")[0],
                    "status": "not-attempted",
                    "reason": "pilot limit" if key in omitted else "unreviewed or shared rig excluded",
                }
            )
        summary = _write_geometry_report(stage, rows, len(models), len(selected))
        _publish_geometry_output(stage, tree, output, evidence)
        return summary


def _run_geometry_workers(
    blender: str,
    jobs: int,
    data: Path,
    stage: Path,
    tree: Path,
    models: dict[str, str],
    selected: list[str],
) -> list[dict]:
    workers = min(jobs, len(selected))
    plans = []
    for j in range(workers):
        plan_file, results = stage / f"plan-{j}.json", stage / f"results-{j}.jsonl"
        plan = {
            "data": str(data),
            "output": str(tree),
            "rig": models.get(RIG),
            "result": str(results),
            "routes": [models[k] for k in selected[j::workers]],
        }
        plan_file.write_text(json.dumps(plan, ensure_ascii=False), encoding="utf-8")
        plans.append((plan_file, results))

    def run(plan):
        plan_file, results = plan
        cmd = [
            blender,
            "--background",
            "--factory-startup",
            "--threads",
            "1",
            "--python-exit-code",
            "1",
            "--python",
            str(Path(__file__).resolve()),
            "--",
            "_worker",
            str(plan_file),
        ]
        with plan_file.with_suffix(".log").open("x", encoding="utf-8") as log:
            p = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, check=False)
        if p.returncode:
            raise RuntimeError(plan_file.with_suffix(".log").read_text(encoding="utf-8")[-4000:])
        return [json.loads(line) for line in results.read_text(encoding="utf-8").splitlines()]

    with ThreadPoolExecutor(max_workers=workers) as pool:
        return [r for batch in pool.map(run, plans) for r in batch]


def _write_geometry_report(
    stage: Path,
    rows: list[dict],
    source_count: int,
    attempted_count: int,
) -> dict:
    counts = Counter((r["domain"], r["status"]) for r in rows)
    with (stage / "models.csv").open("x", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, FIELDS)
        w.writeheader()
        w.writerows(sorted(rows, key=lambda r: pack.route(r["path"])))
    summary = {
        "method": "Blender 4.3.2 conservative source-bound half-edge refinement; not ImageGen",
        "source_models": source_count,
        "attempted": attempted_count,
        "refined": sum(r["status"] == "refined" for r in rows),
        "by_domain": {
            domain: {status: counts[domain, status] for status in ("refined", "preserved", "not-attempted")}
            for domain in sorted({r["domain"] for r in rows})
        },
    }
    (stage / "model-summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    return summary


def _publish_geometry_output(stage: Path, tree: Path, output: Path, evidence: Path) -> None:
    pack.fresh_directory(output)
    tree.rename(output)
    for file in ("models.csv", "model-summary.json"):
        dest = evidence / file
        old = pack.file_status(dest, missing=True)
        if old and not dest.is_file():
            raise ValueError(f"invalid evidence file: {dest}")
        with tempfile.NamedTemporaryFile(prefix=f".{file}.", dir=evidence, delete=False) as f:
            tmp = Path(f.name)
            try:
                with (stage / file).open("rb") as src:
                    shutil.copyfileobj(src, f)
                f.close()
                os.replace(tmp, dest)
            finally:
                tmp.unlink(missing_ok=True)


def main(argv: Sequence[str] | None) -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    for opt in ("data", "output", "evidence"):
        parser.add_argument(f"--{opt}", required=True, type=Path)
    parser.add_argument("--blender", default="blender")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--include", action="append", default=[])
    parser.add_argument("--limit", type=int)
    a = parser.parse_args(argv)
    try:
        result = build(
            a.data, a.output, a.evidence, blender=a.blender, jobs=a.jobs, overrides=a.include, limit=a.limit
        )
    except (OSError, ValueError, RuntimeError) as exc:
        parser.exit(2, f"Blender geometry: {exc}\n")
    print(json.dumps(result, ensure_ascii=False))


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else sys.argv[1:]
    if args and args[0] == "_worker":
        _worker(Path(args[1]))
    else:
        main(args)
