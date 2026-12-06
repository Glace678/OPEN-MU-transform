#!/usr/bin/env python3
"""Verify private single-texture ImageGen results and make a v2 coverage batch.

Each input stage is a finished bake.py run with guide/, output/ and evidence/.
A candidate can be archived after rejection but does not become a package
member. Actual first-party call provenance still originates outside Python.
"""
from __future__ import annotations

import argparse
from collections import Counter
import csv
import hashlib
import io
import json
from pathlib import Path
import shutil
import sys
import tempfile

from PIL import Image

import bake
import coverage_inventory as inventory
import overhaul_package as pack
import textures

PROVIDER = "OpenAI built-in ImageGen"
BASE_COUNT = 7551
FORMAT = "openmu-hd-coverage-batch-v1"
GOAL = BASE_COUNT * 9 // 10 + 1


def _json(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def _digest(raw):
    return hashlib.sha256(raw).hexdigest()


def _pixel_digest(img):
    return _digest(b"PNG-RGBA\0" + img.width.to_bytes(4, "little")
                   + img.height.to_bytes(4, "little") + img.convert("RGBA").tobytes())


def _keyed(rows, field, *, folded=False):
    result = {}
    for row in rows:
        k = row[field].casefold() if folded else row[field]
        if k in result:
            raise ValueError(f"duplicate {field}: {k}")
        result[k] = row
    return result


def _verify_png(path: Path, ref: dict):
    raw = pack.bounded_bytes(path, pack.MAX_AUXILIARY)
    if _digest(raw) != ref["sha256"]:
        raise ValueError(f"raw ImageGen PNG differs from reference manifest: {path.name}")
    with Image.open(io.BytesIO(raw), formats=("PNG",)) as img:
        if getattr(img, "n_frames", 1) != 1 or img.size != (int(ref["width"]), int(ref["height"])):
            raise ValueError(f"not an original singly-framed ImageGen PNG: {path.name}")
        img.verify()
    with Image.open(io.BytesIO(raw), formats=("PNG",)) as img:
        return _pixel_digest(img)


def _baseline(ledger: dict):
    rows = _keyed(ledger["rows"], "route")
    if len(rows) != BASE_COUNT or len(ledger["rows"]) != BASE_COUNT:
        raise ValueError("source snapshot does not contain the frozen 7,551 original paths")
    return rows


def _save_csv(path, columns, rows):
    with path.open("x", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, columns, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(rows)


def _check_routes(row, ref, src, accepted):
    path = row["path"]
    if ref["path"] != path or row["source_sha256"] != src["bytes_sha256"] or path != src["path"]:
        raise ValueError(f"reference or source evidence path/identity drift: {path}")
    if row["reference_status"] != ref["status"]:
        raise ValueError(f"bake/reference verdict mismatch: {path}")
    if ref["status"] not in {"accepted", "rejected"} or ref["tool_provenance"] != PROVIDER:
        raise ValueError(f"input must be a concluded first-party ImageGen result: {path}")
    if row["reference_sha256"] != ref["sha256"]:
        raise ValueError(f"bake/reference SHA mismatch: {path}")
    if ref["status"] == "accepted":
        if path.casefold() in accepted:
            raise ValueError(f"this asset is already verified; no coverage credit for a retry: {path}")
        if (row["status"], row["method"]) != ("baked", "imagegen-registered"):
            raise ValueError(f"wrong production method for accepted texture: {path}")
        if row["output_sha256"] != ref["baked_output_sha256"]:
            raise ValueError(f"bake/reference output SHA mismatch: {path}")
    elif row["status"] != "skipped" or row["method"] != "original":
        raise ValueError(f"the bake emitted a fallback instead of preserving original: {path}")


def _stage(inputs, raw_dir, baked_dir, evidence_dir, baseline):
    prior = {k: row for k, row in baseline.items() if row["prior_status"] == "prior-manifest-accepted"}
    # Historic Stage B only has SHA-256 of exact raw PNG bytes. Data from this
    # release additionally compares decoded pixels to catch metadata-only duplicates.
    prior_refs = {r["prior_reference_sha256"] for r in prior.values() if r.get("prior_reference_sha256")}
    prior_outputs = {r["prior_output_sha256"] for r in prior.values() if r.get("prior_output_sha256")}
    changed, seen, raw_pixels, stage_receipts = {}, {}, set(), {}
    tex_rows, ref_rows = [], []
    for stage in inputs:
        stage = pack.checked_path(stage, directory=True)
        ev = stage / "evidence"
        tex = _keyed(inventory.read_csv(ev / "textures.csv"), "path", folded=True)
        refs = _keyed(inventory.read_csv(ev / "art-references.csv"), "path", folded=True)
        if tex.keys() != refs.keys():
            raise ValueError(f"every stage row needs matching generated provenance: {stage.name}")
        for route in sorted(tex):
            if route not in baseline or route in seen:
                raise ValueError(f"unknown or duplicated batch route: {route}")
            row, ref = tex[route], refs[route]
            src = baseline[route]
            _check_routes(row, ref, src, prior)
            raw_name = ref["file_name"]
            if Path(raw_name).name != raw_name or not bake.KEY.fullmatch(raw_name) or not raw_name.endswith(".png"):
                raise ValueError(f"invalid private reference name: {raw_name}")
            img = pack.checked_path(stage / "guide" / raw_name)
            pixels = _verify_png(img, ref)
            if pixels in raw_pixels or ref["sha256"] in prior_refs:
                raise ValueError(f"reused generated reference pixels/bytes: {route}")
            raw_pixels.add(pixels)
            # Use durable source-path ID so two artists may name their input
            # leaf alike without overwriting or losing its exact bytes.
            stable_key = src["id"]
            if not pack._sha_shape(stable_key):
                raise ValueError("invalid source snapshot id")
            copied_name = stable_key + ".png"
            (raw_dir / copied_name).write_bytes(img.read_bytes())
            if ref["status"] == "accepted":
                asset = pack.checked_path(stage / "output" / Path(row["path"]))
                if asset.relative_to(stage / "output").as_posix() != row["path"]:
                    raise ValueError("unexpected baked path")
                copied = baked_dir / row["path"]
                copied.parent.mkdir(parents=True, exist_ok=True)
                if row["output_sha256"] in prior_outputs:
                    raise ValueError(f"reused encoded output payload: {route}")
                prior_outputs.add(row["output_sha256"])
                shutil.copyfile(asset, copied)
                changed[route] = src
            seen[route] = {
                "id": stable_key, "path": src["path"], "source_sha256": src["bytes_sha256"],
                "source_pixels_sha256": src.get("pixels_sha256", ""),
                "reference_sha256": ref["sha256"], "reference_pixels_sha256": pixels,
                "reference_file": copied_name, "output_sha256": row.get("output_sha256", ""),
                "result": ref["status"], "reason": row.get("reason", ""),
                "stage": stage.name,
            }
            ref_rows.append(dict(ref, key=stable_key, file_name=copied_name))
            tex_rows.append(row)
        for path in (stage / "imagegen-prompts.json", ev / "first-party-receipts.json",
                     ev / "imagegen-prompts.json"):
            if pack.file_status(path, missing=True):
                data = json.loads(pack.bounded_bytes(pack.checked_path(path), 4 << 20))
                stage_receipts.setdefault(stage.name, {})[path.name] = data
    if not changed:
        raise ValueError("no accepted replacement textures to package")
    installed = prior | changed
    paths_seen = len(installed)
    unique = {r["pixels_sha256"] for r in installed.values() if r.get("pixels_sha256")}
    unique_total = len({r["pixels_sha256"] for r in baseline.values() if r.get("pixels_sha256")})
    checkpoint = {
        "format": FORMAT, "goal_paths_strictly_over_90_percent": GOAL,
        "frozen_paths": BASE_COUNT, "new_accepted": len(changed),
        "prior_accepted": len(prior), "accepted_after_install": paths_seen,
        "remaining_paths_to_goal": max(0, GOAL - paths_seen),
        "path_coverage_percent": round(paths_seen * 100 / BASE_COUNT, 4),
        "unique_source_content_covered": len(unique), "unique_source_content_total": unique_total,
        "unique_source_content_percent": round(len(unique) * 100 / unique_total, 4) if unique_total else 0,
        "new_named_domains": dict(Counter(r["domain"] for r in changed.values())),
        "attempts": list(seen.values()),
    }
    _save_csv(evidence_dir / "textures.csv", bake.TEXTURE_COLUMNS, tex_rows)
    _save_csv(evidence_dir / "art-references.csv", bake.REF_COLUMNS, ref_rows)
    _json(evidence_dir / "coverage.json", checkpoint)
    if stage_receipts:
        _json(evidence_dir / "imagegen-prompts.json", stage_receipts)
    return checkpoint


def release(data: Path, ledger: Path, inputs: list[Path], out: Path):
    baseline = _baseline(json.loads(ledger.read_text(encoding="utf-8")))
    out = pack.fresh_directory(out)
    data = pack.checked_path(data, directory=True)
    pack.independent(out, data, *inputs)
    with tempfile.TemporaryDirectory(prefix=".coverage-release-", dir=out.parent) as scratch:
        scratch = Path(scratch)
        refs, baked, evidence = [scratch / n for n in ("references", "baked", "evidence")]
        for p in (refs, baked, evidence):
            p.mkdir(mode=0o700)
        checkpoint = _stage(inputs, refs, baked, evidence, baseline)
        ready = scratch / "release"
        obj = pack.build(data, baked, ready, references=refs, evidence=evidence, require_evidence=True)
        if obj["assets"] != checkpoint["new_accepted"] or obj["verified_evidence"]["imagegen_baked"] != obj["assets"]:
            raise ValueError("installer and confirmed coverage totals disagree")
        checkpoint["manifest_sha256"] = pack.digest_file(ready / "packages.json")
        _json(ready / "coverage-checkpoint.json", checkpoint)
        if pack.file_status(out, missing=True):
            raise FileExistsError("release destination appeared after verification")
        ready.rename(out)
    return checkpoint


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ("data", "ledger", "out"):
        p.add_argument("--" + arg, type=Path, required=True)
    p.add_argument("--input", type=Path, action="append", required=True)
    args = p.parse_args()
    try:
        result = release(args.data, args.ledger, args.input, args.out)
    except (ValueError, OSError, KeyError, TypeError) as e:
        p.exit(2, f"Coverage release rejected: {e}\n")
    print(json.dumps({k: v for k, v in result.items() if k != "attempts"}, ensure_ascii=False))


if __name__ == "__main__":
    main()
