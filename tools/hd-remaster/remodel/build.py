"""Coordinate offline mesh and texture rebuilds without touching original assets.

The build is complete only when all Blender journals and texture jobs succeed.
Source, output, and map paths are Data-relative in both journals. Blender runs
out of process; texture jobs are immutable inputs for the Python worker pool.
"""

from __future__ import annotations

import argparse
from collections import defaultdict
from collections.abc import Sequence
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from dataclasses import dataclass
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import catalog
from surface import rebuild

DEFAULT_TEXTURE_SIZE_PX = 1024
REFERENCE_TEXTURE_SIZE_PX = 2048
MAX_WORKER_COUNT = 16
PRIORITY_MODEL_PREFIXES = ("npc/smith01", "npc/elfmerchant01", "npc/snowmerchant01", "item/axe01")


@dataclass(frozen=True)
class TextureJob:
    """One material input, its authored maps, and a distinct output destination."""

    source: Path
    destination: Path
    relative_path: str
    model_paths: list[str]
    maps_directory: Path
    reference: Path | None
    size_px: int


@dataclass(frozen=True)
class GeometryJob:
    """One Blender subprocess with its own plan and diagnostic log."""

    command: list[str]
    log: Path


def dump(path: Path, payload: object) -> None:
    formatted = json.dumps(payload, indent=2, ensure_ascii=False, allow_nan=False)
    path.write_text(formatted + "\n")


def texture_job(job: TextureJob) -> dict[str, object]:
    maps = sorted(job.maps_directory.glob("*.png"))
    return rebuild(
        job.source, job.destination, job.relative_path, job.model_paths, maps, job.reference, job.size_px
    )


def worker(command: Sequence[str], log: Path) -> None:
    with log.open("w") as stream:
        subprocess.run(command, check=True, stdout=stream, stderr=subprocess.STDOUT)


def _run_geometry_job(job: GeometryJob) -> None:
    worker(job.command, job.log)


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--references", type=Path, help="optional registered PNGs, e.g. Player/skin_wizard_01.png")
    parser.add_argument(
        "--size",
        type=int,
        choices=(DEFAULT_TEXTURE_SIZE_PX, REFERENCE_TEXTURE_SIZE_PX),
        default=DEFAULT_TEXTURE_SIZE_PX,
    )
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--blender", default="blender")
    parser.add_argument("--only", nargs="+", help="explicit Data-relative models for a labeled pilot")
    return parser


def _select_models(
    manifest: dict[str, dict],
    requested: Sequence[str] | None,
) -> list[str]:
    selected = [path for path, record in manifest.items() if record.get("slots") is not None]
    if not requested:
        return selected
    lookup = {path.lower(): path for path in selected}
    return [lookup[path.lower()] for path in requested]


def _copy_passthroughs(
    source: Path,
    tree: Path,
    manifest: dict[str, dict],
    selected: set[str],
    *,
    is_pilot: bool,
) -> None:
    for path, record in manifest.items():
        unchanged_model = path in selected and not record.get("slots")
        shared_data = not is_pilot and record["kind"] in ("skeleton-source-exception", "item-table")
        if not unchanged_model and not shared_data:
            continue
        destination = tree / path
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source / path, destination)


def _model_usage(manifest: dict[str, dict], meshes: Sequence[str]) -> defaultdict[str, list[str]]:
    uses: defaultdict[str, list[str]] = defaultdict(list)
    for path in meshes:
        for slot in manifest[path]["slots"]:
            material_paths = [route["resolved"] for route in slot["routes"] if route.get("resolved")]
            for material_path in material_paths:
                uses[material_path].append(path)
    return uses


def _mesh_order(path: str, manifest: dict[str, dict]) -> tuple[int, int]:
    normalized = path.lower()
    featured = normalized.startswith(PRIORITY_MODEL_PREFIXES) or "class0" in normalized
    triangle_count = sum(slot["triangles"] for slot in manifest[path]["slots"])
    return int(not featured), -triangle_count


def _geometry_jobs(
    args: argparse.Namespace,
    meshes: Sequence[str],
    source: Path,
    output: Path,
    tree: Path,
) -> list[GeometryJob]:
    jobs = []
    for index in range(min(args.jobs, len(meshes))):
        plan = {
            "references": str(args.references.resolve()) if args.references else None,
            "root": str(source),
            "out": str(tree),
            "maps": str(output / "maps"),
            "models": meshes[index :: args.jobs],
            "catalog": str(output / "source.json"),
            "journal": str(output / f"mesh-{index}.jsonl"),
        }
        plan_file = output / f"jobs-{index}.json"
        dump(plan_file, plan)
        command = [
            args.blender,
            "--background",
            "--factory-startup",
            "--threads",
            "1",
            "--python-exit-code",
            "1",
            "--python",
            str(HERE / "sculpt_blender.py"),
            "--",
            str(plan_file),
        ]
        jobs.append(GeometryJob(command, output / f"blender-{index}.log"))
    return jobs


def _texture_jobs(
    args: argparse.Namespace,
    manifest: dict[str, dict],
    uses: defaultdict[str, list[str]],
    source: Path,
    output: Path,
    tree: Path,
) -> list[TextureJob]:
    jobs = []
    for path, record in manifest.items():
        if record["kind"] != "texture" or (args.only and path not in uses):
            continue
        reference = args.references / Path(path).with_suffix(".png") if args.references else None
        if reference is not None and not reference.is_file():
            reference = None
        size_px = REFERENCE_TEXTURE_SIZE_PX if reference else args.size
        jobs.append(
            TextureJob(source / path, tree / path, path, uses[path], output / "maps" / path, reference, size_px)
        )
    return jobs


def main() -> None:
    parser = _parser()
    args = parser.parse_args()
    source = args.data.resolve()
    output = args.out.resolve()
    if output == source or source in output.parents or output in source.parents or output.exists():
        parser.error("fresh independent output required")
    if not 1 <= args.jobs <= MAX_WORKER_COUNT:
        parser.error(f"jobs must be between 1 and {MAX_WORKER_COUNT}")

    output.mkdir(parents=True, mode=0o700)
    tree = output / "Data"
    tree.mkdir()
    manifest = catalog.scan(source)
    dump(output / "source.json", manifest)
    selected = _select_models(manifest, args.only)
    meshes = [path for path in selected if manifest[path].get("slots")]
    material_usage = _model_usage(manifest, meshes)
    _copy_passthroughs(source, tree, manifest, set(selected), is_pilot=bool(args.only))
    meshes.sort(key=lambda path: _mesh_order(path, manifest))
    geometry_jobs = _geometry_jobs(args, meshes, source, output, tree)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        list(pool.map(_run_geometry_job, geometry_jobs))

    texture_jobs = _texture_jobs(args, manifest, material_usage, source, output, tree)
    with (output / "textures.jsonl").open("w") as journal, ProcessPoolExecutor(max_workers=args.jobs) as pool:
        for result in pool.map(texture_job, texture_jobs, chunksize=2):
            journal.write(json.dumps(result) + "\n")
            journal.flush()
    dump(
        output / "complete.json",
        {"pilot": bool(args.only), "mesh_files": len(meshes), "textures": len(texture_jobs)},
    )


if __name__ == "__main__":
    main()
