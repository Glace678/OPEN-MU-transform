#!/usr/bin/env python3
"""Inventory original native texture paths without baking or modifying them.

Run beside bake.py. The optional previous ledger freezes the source snapshot.
Only matching provenance, source and package manifests establish accepted work.
A source-only registration probe is diagnostic, never accepted work.
"""
from __future__ import annotations

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import csv
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re

import bake
import coverage_routes
import numpy as np
import retouch
import textures
import uv
from PIL import Image, ImageFilter

FORMAT = "openmu-hd-coverage-inventory-v1"
HASH = re.compile(r"[0-9a-f]{64}")
FIXED_DOMAINS = {"interface", "logo", "skill", "effect"}
TEXTURE_SUFFIX = {".ozj", ".ozt"}
MUTABLE = {"interface/fontinput.ozt", "interface/fonttest.ozt", "interface/guild.ozt",
           "object31/flag.ozt"}
TERRAIN_TILES = re.compile(
    r"(?:tilegrass0[12](?:_r)?|tileground0[123]|tilewater01|tilewood01|tilerock0[1-7]|"
    r"exttile(?:0[1-9]|1[0-6]))\.ozj|(?:alphatileground0[123]|alphatile01|tilegrass0[123])\.ozt"
)
TERRAIN_LIGHT = re.compile(r"terrainlight[12]?\.ozj")
TERRAIN_SPRITE = {"leaf01.ozt", "leaf01.ozj", "leaf02.ozj"}
LITERAL_LOAD = re.compile(r'\bLoadBitmap\s*\(\s*L"([^"\n]+)"\s*,')
TABLE_BITMAP_LOAD = re.compile(r'\{\s*L"([^"\n]+)"\s*,\s*BITMAP_')
COMMENTS = re.compile(r'("(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\')|//[^\n]*|/\*[\s\S]*?\*/')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_csv(path):
    with path.open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def canonical_paths(data):
    paths = {}
    for file in sorted(data.rglob("*")):
        rel = file.relative_to(data)
        if len(rel.parts) < 2 or not bake.DOMAINS.fullmatch(rel.parts[0]):
            continue
        if rel.suffix.lower() not in TEXTURE_SUFFIX or not file.is_file():
            continue
        bake._allowed(data, rel.as_posix())
        key = rel.as_posix().casefold()
        if key in paths:
            raise ValueError(f"casefold collision: {paths[key].relative_to(data)} and {rel}")
        paths[key] = file
    return paths


def literal_routes(engine, wanted):
    routes = set()
    for file in engine.rglob("*.cpp"):
        content = file.read_text(encoding="utf-8", errors="replace")
        text = COMMENTS.sub(lambda m: m[1] or " ", content)
        for literal in LITERAL_LOAD.findall(text) + TABLE_BITMAP_LOAD.findall(text):
            normalized = literal.replace("\\\\", "/").casefold().removeprefix("data/")
            route = uv._texture_name(normalized.encode("latin-1", errors="replace"))
            if route in wanted:
                routes.add(route)
    return routes


def dynamic_route(key):
    folder, name = key.split("/", 1)
    if not folder.startswith("world"):
        return ""
    if TERRAIN_TILES.fullmatch(name):
        return "world-mapmanager-tile-call-family"
    if TERRAIN_LIGHT.fullmatch(name):
        return "world-cpu-terrain-light-special-loader"
    if name in TERRAIN_SPRITE:
        return "world-mapmanager-leaf-call-family"
    if name == "mini_map.ozt":
        return "world-minimap-fixed-rectangle"
    weather = {"world1/rain011.ozt", "world1/rain01.ozt", "world1/rain02.ozt", "world10/rain03.ozt"}
    if key in weather:
        return "world-mapmanager-weather-call-family"
    return ""


def package_entries(manifest):
    entries = {}
    for volume in manifest["packages"]:
        if not HASH.fullmatch(volume["sha256"]) or not 0 < volume["bytes"] < 140_000_000:
            raise ValueError(f"invalid volume: {volume['file']}")
        for entry in volume["entries"]:
            route = entry["path"].casefold()
            if route in entries or not HASH.fullmatch(entry["sha256"]):
                raise ValueError(f"invalid/duplicate package entry: {route}")
            entries[route] = (volume["kind"], entry["sha256"])
    return entries


def read_provenance(evidence):
    packages = package_entries(json.loads((evidence / "packages.json").read_text(encoding="utf-8")))
    references = {}
    for row in read_csv(evidence / "art-references.csv"):
        key = row["path"].casefold()
        if key in references:
            raise ValueError(f"duplicate reference path: {key}")
        references[key] = row
    out = {}
    for row in read_csv(evidence / "textures.csv"):
        key = row["path"].casefold()
        if key in out:
            raise ValueError(f"duplicate evidence route: {key}")
        if (row["status"], row["method"]) != ("baked", "imagegen-registered"):
            out[key] = (row, None)
            continue
        ref = references.get(key, {})
        record = packages.get(f"data/hdcache/rebuilt-v2/{key}.mhd", ())
        image = packages.get(f"references/{ref.get('file_name', '').casefold()}", ())
        verified = (
            ref.get("status") == "accepted" and ref.get("tool_provenance") == "OpenAI built-in ImageGen"
            and row["reference_sha256"] == ref.get("sha256")
            and row["output_sha256"] == ref.get("baked_output_sha256")
            and HASH.fullmatch(row["output_sha256"]) is not None
            and record[:1] == ("install",) and image == ("references", row["reference_sha256"])
        )
        if not verified:
            raise ValueError(f"inconsistent ImageGen manifests: {key}; {record=}, {image=}")
        out[key] = (row, ref)
    return out


def load_coverage_batches(directories):
    """Keep manifest-bound accepted paths even when later retries failed."""
    evidence = {}
    for path in directories:
        for route, record in read_provenance(path).items():
            previous = evidence.get(route)
            if not previous or record[1] or not previous[1]:
                evidence[route] = record
    return evidence


def registration_possible(source, visible):
    """Necessary source-only registration limits; never evaluate a fake guide."""
    height, width = visible.shape
    if np.count_nonzero(visible) < 24:
        return False
    native = retouch._luma(source)
    blurred = Image.fromarray(native.astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.4))
    highpass = native - np.asarray(blurred)
    cols = width // min(width, max(12, width // 4))
    rows = height // min(height, max(12, height // 4))
    xs = np.linspace(0, width, cols + 1, dtype=int)
    ys = np.linspace(0, height, rows + 1, dtype=int)
    for top, bot in zip(ys, ys[1:]):
        for left, right in zip(xs, xs[1:]):
            vis = visible[top:bot, left:right]
            if np.count_nonzero(vis) < 24:
                continue
            yy, xx = np.indices(vis.shape)
            holdout = (xx + 2 * yy) % 3 == 0
            source_tile = highpass[top:bot, left:right]
            if all(retouch._unit_response(source_tile, source_tile, part) > 0
                   for part in (vis & holdout, vis & ~holdout)):
                return True
    return False


def legacy_mode(key, record, tile):
    if coverage_routes.exact_route(key, record):
        return "certified-fixed-rectangle"
    if record and record.faces and not record.uncertain:
        return "bmd-uv-mask"
    if key.split("/", 1)[0] in FIXED_DOMAINS or tile:
        return "fixed-rectangle-policy"
    return ""


def legacy_coverage(source, mode, record, tile):
    if mode == "bmd-uv-mask":
        return uv.mask(record, source.size, repeat=tile)
    if mode in {"fixed-rectangle-policy", "certified-fixed-rectangle"}:
        coverage = np.zeros((source.height, source.width), dtype=bool)
        coverage[1:-1, 1:-1] = True
        return coverage
    return None


@dataclass(frozen=True)
class View:
    data: Path
    models: dict
    literals: set
    provenance: dict
    max_side: int


def inspection_row(view, key, file, source_sha):
    provenance, ref = view.provenance.get(key, ({}, None))
    prior = "unattempted"
    if provenance:
        prior = "source-stale"
        if provenance["source_sha256"] == source_sha:
            prior = "prior-manifest-accepted" if ref else (provenance.get("reference_status") or "deterministic-only")
    exact = file.relative_to(view.data).as_posix()
    candidate = view.models.get(key)
    try:
        additive, tile = bake._material_policy({}, exact, candidate)
    except ValueError:
        additive = tile = False
    route = coverage_routes.exact_route(key, candidate)
    return dict(
        id=digest(key.encode("ascii")), route=key, path=exact, domain=key.split("/", 1)[0],
        suffix=file.suffix.lower(), bytes_sha256=source_sha, prior_status=prior,
        prior_reference_sha256=ref["sha256"] if ref else provenance.get("reference_sha256", ""),
        prior_output_sha256=provenance.get("output_sha256", ""),
        bmd_users=sorted(candidate.users) if candidate else [],
        repeat_uv=bool(candidate and candidate.needs_repeat_review),
        uncertain_uv=bool(candidate and candidate.uncertain),
        literal_loadbitmap=key in view.literals, dynamic_route=dynamic_route(key),
        tileable=tile, additive=additive, legacy_registration_mode=legacy_mode(key, candidate, tile),
        fixed_rectangle_source_evidence=list(route.load_proof + route.draw_proof) if route else [],
    )


def inspect(view, key, file):
    try:
        raw = textures._read(file)
    except textures.TextureError as err:
        with file.open("rb") as stream:
            row = inspection_row(view, key, file, hashlib.file_digest(stream, "sha256").hexdigest())
        return row | {"gate": "decode-rejected", "decode_error": str(err)}
    row = inspection_row(view, key, file, digest(raw))
    try:
        source = textures._decode(raw, file.suffix.lower())
    except (ValueError, OSError) as err:
        return row | {"gate": "decode-rejected", "decode_error": str(err)}
    row.update(width=source.width, height=source.height, channels=len(source.getbands()),
               pixels_sha256=digest(f"{source.mode}:{source.width}:{source.height}:".encode() + source.tobytes()))
    record = view.models.get(key)
    tile = row["tileable"]
    if key in coverage_routes.ROUTES and not row["fixed_rectangle_source_evidence"]:
        return row | {"gate": "audited-rectangle-consumer-conflict"}
    try:
        bake._scale_for(source.size, 2, view.max_side)
    except ValueError:
        return row | {"gate": "no-genuine-2x-under-cap"}
    if key in MUTABLE:
        return row | {"gate": "mutable-runtime-excluded"}
    if row["dynamic_route"] == "world-cpu-terrain-light-special-loader":
        return row | {"gate": "unsupported-runtime-loader"}
    if tile and row["domain"].startswith(("world", "object")) and tuple(source.size) != uv.pot(source.size):
        return row | {"gate": "npot-required-repeat-runtime-excluded"}
    visible = legacy_coverage(source, row["legacy_registration_mode"], record, tile)
    if visible is None:
        return row | {"gate": "needs-authoritative-layout-evidence"}
    if source.mode == "RGBA":
        visible &= np.asarray(source)[:, :, 3] >= 224
    row["visible_texels"] = int(np.count_nonzero(visible))
    if registration_possible(source, visible):
        return row | {"gate": "source-structure-candidate"}
    return row | {"gate": "no-registerable-source-structure"}


def summarize(rows):
    prior = Counter(r["prior_status"] for r in rows)
    gates = Counter(r["gate"] for r in rows)
    accepted_or_candidate = sum(
        r["gate"] == "source-structure-candidate" or r["prior_status"] == "prior-manifest-accepted" for r in rows
    )
    without_bmd = [r for r in rows if not r["bmd_users"]]
    fixed_layout = [r for r in rows if r.get("legacy_registration_mode") == "fixed-rectangle-policy"]
    audited_layout = [r for r in rows if r["legacy_registration_mode"] == "certified-fixed-rectangle"]
    missing_layout = [r for r in rows if not r["legacy_registration_mode"]]
    missing_native_draw_evidence = [
        r for r in fixed_layout if not r["literal_loadbitmap"] and not r["dynamic_route"]
    ]
    return {
        "paths": len(rows), "formats": dict(Counter(r["suffix"] for r in rows)),
        "dimensions": dict(Counter(f"{r['width']}x{r['height']}" for r in rows if "width" in r).most_common()),
        "byte_unique": len({r["bytes_sha256"] for r in rows}),
        "decoded_pixel_unique": len({r["pixels_sha256"] for r in rows if "pixels_sha256" in r}),
        "bmd_route_paths": sum(bool(r["bmd_users"]) for r in rows),
        "literal_loadbitmap_paths": sum(r["literal_loadbitmap"] for r in rows),
        "without_bmd_routes": len(without_bmd),
        "without_bmd_but_runtime_call_family": sum(
            r["literal_loadbitmap"] or bool(r["dynamic_route"]) for r in without_bmd
        ),
        "legacy_layout_admitted_before_other_gates": len(rows) - len(missing_layout),
        "legacy_layout_missing_but_runtime_call_family": sum(
            r["literal_loadbitmap"] or bool(r["dynamic_route"]) for r in missing_layout
        ),
        "fixed_rectangle_policy_paths": len(fixed_layout),
        "audited_fixed_rectangle_paths": len(audited_layout),
        "audited_fixed_rectangle_source_candidate": sum(
            r["gate"] == "source-structure-candidate" for r in audited_layout
        ),
        "fixed_rectangle_without_indexed_runtime_call": len(missing_native_draw_evidence),
        "dynamic_routes": dict(Counter(r["dynamic_route"] for r in rows if r["dynamic_route"])),
        "gates": dict(gates), "prior_status": dict(prior),
        "legacy_source_candidate_union_prior": accepted_or_candidate,
        "legacy_source_candidate_union_prior_fraction": accepted_or_candidate / len(rows) if rows else None,
    }


def reconcile_previous(previous, rows):
    if previous.get("format") != FORMAT:
        raise ValueError("wrong coverage ledger format")
    old = {r["id"]: r["bytes_sha256"] for r in previous["rows"]}
    new = {r["id"]: r["bytes_sha256"] for r in rows}
    if old != new:
        raise ValueError("original source snapshot changed; refusing to resume with a different denominator")


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__)
    for option in ("data", "output", "previous"):
        cli.add_argument("--" + option, type=Path, required=option != "previous")
    cli.add_argument("--evidence", type=Path, action="append", required=True,
                     help="may repeat to reconcile independently verified batches")
    cli.add_argument("--uv-cache", type=Path, help="reuse the optional private bake.py SQLite route index")
    cli.add_argument("--engine", type=Path, default=Path(__file__).resolve().parents[3] / "MuMain/src/source")
    cli.add_argument("--max-side", type=int, default=2048, choices=(1024, 2048, 4096))
    cli.add_argument("--workers", type=int, default=4, choices=range(1, 17), metavar="1..16")
    cli.add_argument("--expected-paths", type=int, default=7551)
    cli.add_argument("--target", type=int, default=6796)
    args = cli.parse_args(argv)
    data = args.data.resolve()
    output = args.output.resolve()
    if output == data or data in output.parents:
        cli.error("ledger cannot be written inside original Data")
    paths = canonical_paths(data)
    if len(paths) != args.expected_paths:
        cli.error(f"source denominator {len(paths)} does not match expected {args.expected_paths}")
    provenance = load_coverage_batches(args.evidence)
    print(f"{len(paths)} canonical routes; scanning original models", flush=True)
    if args.uv_cache is None:
        models, diagnostics = uv.collect(data, set(paths))
    else:
        models, diagnostics = bake._collect_cached_uv(data, set(paths), args.uv_cache.absolute())
    view = View(data, models, literal_routes(args.engine, paths), provenance, args.max_side)
    print(f"{len(models)} BMD-routed textures; evaluating legacy registration gates", flush=True)
    rows = []
    with ThreadPoolExecutor(args.workers) as workers:
        for row in workers.map(lambda p: inspect(view, *p), paths.items()):
            rows.append(row)
            if len(rows) % 1000 == 0:
                print(f"{len(rows)} / {len(paths)} paths inspected", flush=True)
    if args.previous:
        reconcile_previous(json.loads(args.previous.read_text(encoding="utf-8")), rows)
    grouped = {}
    for row in rows:
        grouped.setdefault(row["domain"], []).append(row)
    summary = summarize(rows)
    summary["target"] = args.target
    summary["gap_to_target_under_legacy_diagnostic"] = max(
        0, args.target - summary["legacy_source_candidate_union_prior"]
    )
    ledger = dict(format=FORMAT, summary=summary, model_diagnostics=diagnostics,
                  by_domain={name: summarize(group) for name, group in grouped.items()}, rows=rows)
    output.parent.mkdir(parents=True, exist_ok=True)
    textures._atomic_write(output, json.dumps(ledger, ensure_ascii=False, indent=2).encode())
    print(json.dumps({k: v for k, v in summary.items() if k != "dimensions"}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
