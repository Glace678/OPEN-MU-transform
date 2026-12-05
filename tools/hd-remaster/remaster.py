#!/usr/bin/env python3
"""Faithful HD offline builder. Never writes into a source Data directory.

scan: original inventory.  run: byte-verified private backup, native source load,
real textured pilot, full build, independent contract, native output load and visual
comparison. Until every required gate passes, results stay under 'work', not 'Data'.
"""
from __future__ import annotations

from collections.abc import Callable, Iterable, Sequence

import argparse
from collections import Counter
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from dataclasses import dataclass
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
CATEGORIES = ("Player", "Monster", "NPC")
TYPES = {".bmd", ".ozj", ".ozt"}


class BuildError(ValueError):
    pass


def utc() -> str:
    return datetime.now(timezone.utc).isoformat()


def save(path: Path, value: object) -> None:
    with path.open("w", encoding="utf8") as f:
        json.dump(value, f, indent=2, ensure_ascii=False, sort_keys=True, allow_nan=False)
        f.write("\n")


def digest(path: Path) -> str:
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def independent_roots(source: Path, output: Path) -> None:
    if source.is_relative_to(output) or output.is_relative_to(source):
        raise BuildError("Input and output must be separate trees, neither inside the other")
    if output.exists() or output.is_symlink():
        raise BuildError(f"Output already exists; choose a fresh directory: {output}")


@dataclass(frozen=True)
class Entry:
    rel: str
    section: str
    size: int

    @property
    def kind(self) -> str:
        ext = Path(self.rel).suffix.lower()
        return ext if ext in TYPES else "other"


def inventory(data: Path) -> tuple[dict[str, str], list[str], list[Entry]]:
    """Only walk named asset trees. Refuse symlinks and Windows case collisions."""
    import unicodedata

    key = lambda name: unicodedata.normalize("NFC", name).casefold()
    if not data.is_dir():
        raise BuildError(f"No Data directory: {data}")
    top = list(data.iterdir())
    found, folders, files = {}, [], []
    for section in CATEGORIES:
        matches = [p for p in top if key(p.name) == section.casefold()]
        if len(matches) != 1 or matches[0].is_symlink() or not matches[0].is_dir():
            raise BuildError(f"Need one real Data/{section}/ directory (no aliases or symlinks)")
        start = matches[0]
        found[section] = start.name

        def walk(directory):
            folders.append(directory.relative_to(data).as_posix())
            seen = set()
            for file in sorted(directory.iterdir(), key=lambda p: (key(p.name), p.name)):
                name = key(file.name)
                if name in seen or "\\" in name or ":" in name:
                    raise BuildError(f"Ambiguous or non-portable asset path: {file}")
                seen.add(name)
                rel = file.relative_to(data).as_posix()
                st = file.lstat()
                if stat.S_ISDIR(st.st_mode):
                    walk(file)
                elif stat.S_ISREG(st.st_mode):
                    files.append(Entry(rel, section, st.st_size))
                else:
                    raise BuildError(f"Symbolic link or special file in input: {rel}")

        walk(start)
    return found, sorted(folders), sorted(files, key=lambda f: f.rel)


def with_linked_files(
    source: Path, directories: Iterable[str], core: Sequence[Entry], external: Iterable[str]
) -> tuple[list[str], list[Entry]]:
    """Copy only directly resolved game textures outside the three owned trees."""
    ds, result = set(directories), list(core)
    folded = {f.rel.casefold() for f in core}
    for rel in external:
        path = Path(rel)
        if (
            len(path.parts) < 2
            or path.is_absolute()
            or ".." in path.parts
            or path.suffix.lower() not in {".ozj", ".ozt"}
            or rel.casefold() in folded
        ):
            raise BuildError(f"Invalid/colliding external texture path: {rel}")
        resolved = source / path
        if not resolved.resolve(strict=True).is_relative_to(source) or not resolved.is_file():
            raise BuildError(f"External texture path escapes input: {rel}")
        for part in [path, *path.parents]:
            if (source / part).is_symlink():
                raise BuildError(f"Symlink in texture dependency: {rel}")
            if part != path and part.parts:
                ds.add(part.as_posix())
        folded.add(rel.casefold())
        result.append(Entry(rel, "Shared", resolved.stat().st_size))
    return sorted(ds), sorted(result, key=lambda f: f.rel)


def counts(files: Sequence[Entry]) -> dict[str, dict[str, int]]:
    return {
        section: {
            kind: sum(f.section == section and f.kind == kind for f in files)
            for kind in (".bmd", ".ozj", ".ozt", "other")
        }
        | {"source_bytes": sum(f.size for f in files if f.section == section)}
        for section in (*CATEGORIES, "Shared")
        if section != "Shared" or any(f.section == section for f in files)
    }


def require_domains(files: Sequence[Entry]) -> None:
    for section, totals in counts(files).items():
        if section != "Shared" and (not totals[".bmd"] or not totals[".ozj"] + totals[".ozt"]):
            raise BuildError(f"Empty/incomplete Data/{section}: need both BMDs and textures")


def check_storage(out: Path, files: Sequence[Entry]) -> None:
    # A conservative minimum before allocating anything large; encoded output sizes
    # are content-dependent. Never delete someone's files if the disk later fills.
    total = sum(f.size for f in files)
    if shutil.disk_usage(out.parent).free < 2 * total:
        raise BuildError(f"Not enough space for even two original-sized copies ({2 * total:,} bytes)")


def backup(source: Path, dst: Path, directories: Iterable[str], files: Iterable[Entry]) -> dict[str, str]:
    dst.mkdir()
    for dirname in directories:
        (dst / dirname).mkdir(parents=True, exist_ok=True)
    hashes = {}
    for f in files:
        a, b = source / f.rel, dst / f.rel
        shutil.copy2(a, b)
        h = digest(b)
        if b.stat().st_size != f.size or digest(a) != h:
            raise BuildError(f"Backup verification failed: {f.rel}")
        hashes[f.rel] = h
    return hashes


def require_same_source(
    source: Path,
    old_dirs: Iterable[str],
    files: Sequence[Entry],
    hashes: dict[str, str],
    external: Iterable[str] = (),
) -> None:
    _, new_dirs, snapshot = inventory(source)
    new_dirs, snapshot = with_linked_files(source, new_dirs, snapshot, external)
    if new_dirs != old_dirs or snapshot != files:
        raise BuildError("Source file set or sizes changed after backup")
    for f in snapshot:
        if digest(source / f.rel) != hashes[f.rel]:
            raise BuildError(f"Source changed after backup: {f.rel}")


def command(args: Sequence[str | Path], log: Path, **kwargs) -> None:
    with log.open("w", encoding="utf8") as f:
        proc = subprocess.run([str(a) for a in args], stdout=f, stderr=subprocess.STDOUT, **kwargs)
    if proc.returncode:
        with log.open("rb") as f:
            f.seek(max(0, log.stat().st_size - 2400))
            tail = f.read().decode(errors="replace").strip()
        raise BuildError(f"{Path(str(args[0])).name} exited {proc.returncode}; {log}:\n{tail}")


def executable(name: str | Path) -> str:
    p = shutil.which(str(name))
    if p is None:
        raise BuildError(f"Executable not found: {name}")
    return str(Path(p).resolve())


def prepare_probe(args: argparse.Namespace, work: Path) -> str:
    if args.probe:
        return executable(args.probe)
    cmake = executable("cmake")
    build = work / "native-build"
    command(
        [
            cmake,
            f"-DASSETS_DIR={ROOT}/MuMain/src/bin",
            f"-DTEMPLATE_DIR={ROOT}/MuMain/src/config",
            "-P",
            ROOT / "MuMain/cmake/PrepareAssets.cmake",
        ],
        work / "prepare.log",
    )
    command(
        [
            cmake,
            "-S",
            ROOT / "MuMain",
            "-B",
            build,
            "-DCMAKE_BUILD_TYPE=Release",
            "-DENABLE_EDITOR=OFF",
            "-DBUILD_TESTING=OFF",
            "-DMU_BUILD_HD_ASSET_PROBE=ON",
        ],
        work / "configure.log",
    )
    # Production packet headers are generated by this separate target.
    command([cmake, "--build", build, "--target", "GenWireSizes"], work / "wire.log")
    command(
        [cmake, "--build", build, "--target", "mu_hd_asset_probe", "--parallel", str(args.jobs)],
        work / "compile.log",
    )
    return executable(build / "bin/mu_hd_asset_probe")


def native(probe: str, tree: Path, work: Path, phase: str, files: Sequence[str] | None = None) -> None:
    args = [probe, "--stock", tree] if files is None else [probe, "--stock", "--files", *(tree / f for f in files)]
    env = dict(os.environ)
    env.setdefault("SDL_VIDEODRIVER", "offscreen")
    command(args, work / f"native-{phase}.log", cwd=work, env=env)


def pilot_files(original: Path, sample: dict, files: Sequence[Entry]) -> list[str]:
    import bmd
    import compare

    if "model" in sample:
        names = [sample["model"]]
        folder = sample.get("texture_dir", str(Path(names[0]).parent))
        shared = []
    else:
        names = list(sample["parts"].values())
        folder = sample.get("texture_dir", "Player")
        shared = [sample["skeleton"]]
    result = set()
    for rel in shared:
        result.add(compare.resolve_path(original, rel).relative_to(original).as_posix())
    for rel in names:
        source = compare.resolve_path(original, rel)
        result.add(source.relative_to(original).as_posix())
        model = bmd.load(source)
        for mesh in model.meshes:
            if not mesh.faces:
                continue
            raw = model.meshes[mesh.texture].texture_name
            texture = compare.find_texture(original, folder, raw)
            if texture:
                result.add(texture.relative_to(original).as_posix())
    # Exercise both on-disk texture encodings on an actual input if present.
    for ext in (".ozj", ".ozt"):
        if not any(Path(rel).suffix.lower() == ext for rel in result):
            first = next((f for f in files if f.kind == ext), None)
            if first:
                result.add(first.rel)
    return sorted(result)


def convert_texture(args: tuple[Path, Path, str, int, int]) -> tuple[str, dict]:
    import textures

    original, tree, rel, scale, max_size = args
    try:
        return rel, textures.remaster(original / rel, tree / rel, scale=scale, max_size=max_size)
    except Exception as e:
        raise BuildError(f"{rel}: {e}") from e


def convert(
    blender: str,
    original: Path,
    tree: Path,
    work: Path,
    phase: str,
    selected: Sequence[str],
    skeleton: str | None,
    args: argparse.Namespace,
) -> dict:
    results = {}
    models = [f for f in selected if Path(f).suffix.lower() == ".bmd"]
    texture_files = [f for f in selected if Path(f).suffix.lower() in {".ozj", ".ozt"}]
    # Long-lived Blender processes, one cached skeleton per worker. Texture and
    # mesh workers never compete for RAM in the same phase.
    n = min(args.jobs, len(models))

    def batch(i):
        routes = models[i::n]
        job = work / f"{phase}-geometry-{i}.json"
        done = work / f"{phase}-geometry-result-{i}.json"
        save(
            job,
            {
                "original": str(original),
                "output": str(tree),
                "skeleton": skeleton,
                "files": routes,
                "result": str(done),
            },
        )
        command(
            [
                blender,
                "--background",
                "--factory-startup",
                "--threads",
                "1",
                "--python-exit-code",
                "1",
                "--python",
                HERE / "geometry_batch.py",
                "--",
                job,
            ],
            work / f"{phase}-geometry-{i}.log",
            cwd=work,
        )
        out = json.loads(done.read_text(encoding="utf8"))
        if set(routes) != set(out):
            raise BuildError("Incomplete Blender work batch")
        return out

    if n:
        with ThreadPoolExecutor(max_workers=n) as pool:
            for rec in pool.map(batch, range(n)):
                results.update(rec)
    if texture_files:
        with ProcessPoolExecutor(max_workers=min(args.jobs, len(texture_files))) as pool:
            jobs = ((original, tree, f, args.scale, args.max_size) for f in texture_files)
            for rel, rec in pool.map(convert_texture, jobs, chunksize=1):
                results[rel] = rec
    if set(results) != set(selected):
        raise BuildError(f"{phase} build left missing results")
    return results


def contract(
    original: Path, tree: Path, work: Path, phase: str, files: Sequence[str] | None, max_size: int
) -> None:
    args = [
        sys.executable,
        HERE / "real_contract.py",
        "--original",
        original,
        "--remastered",
        tree,
        "--report",
        work / f"contract-{phase}.json",
        "--max-size",
        str(max_size),
    ]
    if files is not None:
        args += ["--files", *files]
    command(args, work / f"contract-{phase}.log", cwd=work)


def linked_contract(
    original: Path, tree: Path, work: Path, ext_files: Sequence[str], max_size: int, phase: str
) -> None:
    if ext_files:
        from real_contract import texture_contract

        save(
            work / f"contract-{phase}-shared.json",
            {rel: texture_contract(original / rel, tree / rel, max_size) for rel in ext_files},
        )


def visual(
    blender: str, original: Path, tree: Path, work: Path, output: Path, manifest: Path, only: str | None, jobs: int
) -> None:
    args = [
        sys.executable,
        HERE / "compare.py",
        "--original",
        original,
        "--remastered",
        tree,
        "--output",
        output,
        "--blender",
        blender,
        "--threads",
        str(jobs),
    ]
    if manifest:
        args += ["--manifest", manifest]
    if only:
        args += ["--only", only]
    command(args, work / ("visual-pilot.log" if only else "visual-all.log"), cwd=work)


def aggregate(files: Sequence[Entry], records: dict) -> dict:
    report = {}
    for section in (*CATEGORIES, "Shared"):
        group = [f for f in files if f.section == section and f.rel in records]
        if not group and section == "Shared":
            continue
        models = [records[f.rel] for f in group if f.kind == ".bmd"]
        tx = [records[f.rel] for f in group if f.kind in {".ozj", ".ozt"}]
        sizes = Counter(
            f"{r['old_size'][0]}x{r['old_size'][1]} -> {r['new_size'][0]}x{r['new_size'][1]}" for r in tx
        )
        old = sum(r["triangle_equivalents_before"] for r in models)
        new = sum(r["triangles_after"] for r in models)
        report[section] = {
            "models": len(models),
            "old_triangles": old,
            "new_triangles": new,
            "mean_old_triangles": old / len(models) if models else None,
            "mean_new_triangles": new / len(models) if models else None,
            "triangles_ratio": new / old if old else None,
            "textures": len(tx),
            "changed_textures": sum(r["changed"] for r in tx),
            "texture_sizes": dict(sizes),
            "rgba8_base_level_bytes": sum(r["gpu_size"][0] * r["gpu_size"][1] * 4 for r in tx),
        }
    return report


@dataclass(frozen=True)
class _RemasterInputs:
    original_source: Path
    out: Path
    blender: str
    blender_version: str
    player_directory: str
    models: list[str]
    dirs: list[str]
    files: list[Entry]
    references: dict
    external: list[str]
    manifest: Path | None
    selected_sample: dict


def _inspect_remaster_inputs(args: argparse.Namespace) -> _RemasterInputs:
    import compare
    import materials

    original_source, out = args.data.resolve(strict=True), args.out.resolve()
    if args.out.is_symlink():
        raise BuildError("Output may not be a symlink")
    independent_roots(original_source, out)
    found, dirs, files = inventory(original_source)
    require_domains(files)
    models = [f.rel for f in files if f.kind == ".bmd"]
    references, external = materials.audit(original_source, models)
    dirs, files = with_linked_files(original_source, dirs, files, external)
    out.parent.mkdir(exist_ok=True, parents=True)
    check_storage(out, files)
    blender = executable(args.blender)
    version = subprocess.check_output([blender, "--version"], text=True).splitlines()[0]
    if version.split()[:2] != ["Blender", "4.3.2"]:
        raise BuildError(f"Need Blender 4.3.2; found {version}")
    manifest = args.manifest.resolve(strict=True) if args.manifest else None
    samples = compare.validate_manifest(
        json.loads(manifest.read_text(encoding="utf8")) if manifest else compare.default_manifest()
    )
    selected_sample = (
        next((s for s in samples if s["id"] == args.pilot), None)
        if args.pilot
        else next(s for s in samples if s["kind"] == "npc")
    )
    if selected_sample is None:
        raise BuildError(f"No such pilot: {args.pilot}")
    return _RemasterInputs(
        original_source,
        out,
        blender,
        version,
        found["Player"],
        models,
        dirs,
        files,
        references,
        external,
        manifest,
        selected_sample,
    )


def run(args: argparse.Namespace) -> None:
    import numpy
    import PIL

    inputs = _inspect_remaster_inputs(args)
    out = inputs.out
    out.mkdir(mode=0o700)
    # Even when a user chooses a directory inside another Git checkout, make all
    # licensed originals, derivatives, previews and per-asset logs ignored.
    (out / ".gitignore").write_text("*\n", encoding="ascii")
    work = out / "work"
    work.mkdir()
    state = {
        "status": "running",
        "phase": "preflight",
        "issued": utc(),
        "source": str(inputs.original_source),
        "blender": inputs.blender_version,
        "numpy": numpy.__version__,
        "pillow": PIL.__version__,
        "counts": counts(inputs.files),
        "human_art_review": "not performed by this program",
        "linked_textures_outside_categories": inputs.external,
        "crowd_frame_times": "not measured",
        "jobs": args.jobs,
        "max_size": args.max_size,
        "scale": args.scale,
        "pilot": inputs.selected_sample["id"],
    }

    def phase(name: str) -> None:
        state.update(phase=name)
        save(out / "status.json", state)
        print(name, flush=True)

    try:
        _verify_pilot_and_publish(args, inputs, work, state, phase)
    except BaseException as exc:
        state.update(status="failed", error=f"{type(exc).__name__}: {exc}", stopped=utc())
        save(out / "status.json", state)
        raise


def _verify_pilot_and_publish(
    args: argparse.Namespace,
    inputs: _RemasterInputs,
    work: Path,
    state: dict,
    phase: Callable[[str], None],
) -> None:
    import materials

    out = inputs.out
    external = inputs.external
    phase("prepare-native-loader")
    probe = prepare_probe(args, work)
    original, tree = out / "Original", work / "Data"
    phase("verified-private-backup")
    hashes = backup(inputs.original_source, original, inputs.dirs, inputs.files)
    save(out / "original-sha256.json", hashes)
    if materials.audit(original, inputs.models) != (inputs.references, inputs.external):
        raise BuildError("Material links changed while backing up")
    save(out / "material-links.json", inputs.references)
    phase("load-all-original-assets")
    native(probe, original, work, "original")
    for i in range(0, len(external), 64):
        native(probe, original, work, f"original-shared-{i}", external[i : i + 64])
    tree.mkdir()
    for directory in inputs.dirs:
        (tree / directory).mkdir(parents=True, exist_ok=True)
    all_assets = [f.rel for f in inputs.files if f.kind != "other"]
    players = [
        f.rel for f in inputs.files if f.rel.casefold() == f"{inputs.player_directory}/Player.bmd".casefold()
    ]
    skeleton = players[0] if players else None
    phase("convert-representative-pilot")
    subset = pilot_files(original, inputs.selected_sample, inputs.files)
    records = convert(inputs.blender, original, tree, work, "pilot", subset, skeleton, args)
    contract(original, tree, work, "pilot", [p for p in subset if p not in external], args.max_size)
    linked_contract(original, tree, work, [p for p in subset if p in external], args.max_size, "pilot")
    native(probe, tree, work, "pilot", subset)
    visual(
        inputs.blender,
        original,
        tree,
        work,
        out / "pilot-review",
        inputs.manifest,
        inputs.selected_sample["id"],
        args.jobs,
    )
    save(
        out / "pilot.json",
        {"status": "verified-pilot-only", "files": sorted(records), "summary": aggregate(inputs.files, records)},
    )
    if args.pilot_only:
        phase("verify-original-still-identical")
        require_same_source(inputs.original_source, inputs.dirs, inputs.files, hashes, external)
        state.update(status="verified-pilot-only", completed=utc())
        phase("done")
        return
    pilot = _VerifiedPilot(work, probe, original, tree, skeleton, all_assets, records, hashes)
    _publish_complete_tree(args, inputs, pilot, state, phase)


@dataclass(frozen=True)
class _VerifiedPilot:
    """Data and validated outputs carried from the pilot to full publication."""

    work: Path
    probe: str
    original: Path
    tree: Path
    skeleton: str | None
    asset_paths: list[str]
    records: dict
    original_hashes: dict[str, str]


def _publish_complete_tree(
    args: argparse.Namespace,
    inputs: _RemasterInputs,
    pilot: _VerifiedPilot,
    state: dict,
    phase: Callable[[str], None],
) -> None:
    import materials

    out = inputs.out
    external = inputs.external
    original, tree, work = pilot.original, pilot.tree, pilot.work
    all_assets, records, hashes = pilot.asset_paths, pilot.records, pilot.original_hashes
    probe, skeleton = pilot.probe, pilot.skeleton
    phase("convert-all-remaining-assets")
    records.update(
        convert(
            inputs.blender,
            original,
            tree,
            work,
            "remaining",
            [r for r in all_assets if r not in records],
            skeleton,
            args,
        )
    )
    for f in inputs.files:
        if f.kind == "other":
            shutil.copy2(original / f.rel, tree / f.rel)
            if digest(tree / f.rel) != hashes[f.rel]:
                raise BuildError(f"Companion copy differs: {f.rel}")
    if sorted(r for r in records) != sorted(all_assets):
        raise BuildError("Coverage failed: incomplete model/texture inventory")
    phase("independent-binary-contract")
    contract(original, tree, work, "full", None, args.max_size)
    linked_contract(original, tree, work, external, args.max_size, "full")
    if materials.audit(tree, inputs.models) != (inputs.references, inputs.external):
        raise BuildError("Output materials do not resolve to the same paths as the originals")
    phase("load-all-produced-assets")
    native(probe, tree, work, "all")
    for i in range(0, len(external), 64):
        native(probe, tree, work, f"output-shared-{i}", external[i : i + 64])
    phase("render-comparison-atlas")
    visual(inputs.blender, original, tree, work, out / "comparisons", inputs.manifest, None, args.jobs)
    phase("verify-original-still-identical")
    require_same_source(inputs.original_source, inputs.dirs, inputs.files, hashes, external)
    _, verified_dirs, output_files = inventory(tree)
    verified_dirs, output_files = with_linked_files(tree, verified_dirs, output_files, external)
    if verified_dirs != inputs.dirs or [f.rel for f in inputs.files] != [f.rel for f in output_files]:
        raise BuildError("Output tree differs in filenames, directories or case")
    for f in output_files:
        if f.rel in records:
            rec = records[f.rel]
            rec["original_sha256"], rec["result_sha256"] = hashes[f.rel], digest(tree / f.rel)
    totals = aggregate(inputs.files, records)
    save(out / "assets.json", {"format_version": 1, "summaries": totals, "assets": records})
    save(out / "output-sha256.json", {f.rel: digest(tree / f.rel) for f in output_files})
    # Publish only covered assets and directly resolved texture dependencies.
    tree.rename(out / "Data")
    state.update(status="verified", completed=utc(), summaries=totals)
    phase("done")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    commands = ap.add_subparsers(dest="action", required=True)
    scan = commands.add_parser("scan")
    scan.add_argument("--data", required=True, type=Path)
    build = commands.add_parser("run")
    build.add_argument("--data", type=Path, required=True, help="licensed original Data tree")
    build.add_argument("--out", type=Path, required=True, help="fresh, private output directory")
    build.add_argument("--probe", help="prebuilt native mu_hd_asset_probe (otherwise build from source)")
    build.add_argument("--blender", default="blender")
    build.add_argument("--jobs", type=int, choices=range(1, 17), default=min(2, os.cpu_count() or 1))
    build.add_argument("--max-size", type=int, choices=[1024, 2048, 4096], default=2048)
    build.add_argument("--scale", type=int, choices=[2, 4], default=4)
    build.add_argument("--manifest", type=Path, help="override representative roster for an actual client edition")
    build.add_argument("--pilot", help="representative sample ID; default first named NPC")
    build.add_argument("--pilot-only", action="store_true", help="stop after actual source + pilot acceptance")
    args = ap.parse_args()
    try:
        if args.action == "scan":
            _, _, files = inventory(args.data.resolve(strict=True))
            print(json.dumps(counts(files), ensure_ascii=False, indent=2))
            require_domains(files)
        else:
            run(args)
    except (OSError, ValueError, ImportError, RuntimeError, subprocess.SubprocessError) as exc:
        ap.exit(1, f"HD remaster failed: {exc}\n")


if __name__ == "__main__":
    main()
