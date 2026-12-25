#!/usr/bin/env python3
"""Verify private ImageGen results and make a v2 coverage batch.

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
import zipfile

from PIL import Image

import bake
import coverage_atlas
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
        if (getattr(img, "n_frames", 1) != 1 or not 32 <= min(img.size) <= max(img.size) <= 4096
                or img.size != (int(ref["width"]), int(ref["height"]))):
            raise ValueError(f"not a singly-framed ImageGen reference PNG: {path.name}")
        img.verify()
    with Image.open(io.BytesIO(raw), formats=("PNG",)) as img:
        return _pixel_digest(img)


def _baseline(ledger: dict):
    rows = _keyed(ledger["rows"], "route")
    if len(rows) != BASE_COUNT or len(ledger["rows"]) != BASE_COUNT:
        raise ValueError("source snapshot does not contain the frozen 7,551 original paths")
    for key, row in rows.items():
        if (key != row["path"].casefold() or _digest(key.encode("ascii")) != row["id"]
                or not pack._sha_shape(row["bytes_sha256"])):
            raise ValueError(f"source snapshot route, ID or raw identity mismatch: {key}")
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


def _stage_atlas_proof(stage, ev, raw_dir, data, baseline, atlases, refs):
    certified_ids = set()
    if pack.file_status(ev / coverage_atlas.EVIDENCE, missing=True):
        proof, atlas, certified_ids = coverage_atlas.load_stage(stage, data, baseline)
        name = coverage_atlas.raw_member(proof)
        if name in atlases:
            raise ValueError("same raw ImageGen atlas reused across stages")
        dst = raw_dir / name
        dst.parent.mkdir(exist_ok=True)
        dst.write_bytes(atlas)
        atlases[name] = proof
    declared_atlas = {
        r["key"] for r in refs.values() if r.get("reference_origin") == coverage_atlas.ORIGIN
    }
    if certified_ids != declared_atlas:
        raise ValueError(f"atlas crop evidence and reference records differ: {stage.name}")


def _stage_accepted_asset(stage, baked_dir, route, row, src, state):
    asset = pack.checked_path(stage / "output" / Path(row["path"]))
    if asset.relative_to(stage / "output").as_posix() != row["path"]:
        raise ValueError("unexpected baked path")
    copied = baked_dir / row["path"]
    copied.parent.mkdir(parents=True, exist_ok=True)
    if row["output_sha256"] in state["prior_outputs"]:
        raise ValueError(f"reused encoded output payload: {route}")
    state["prior_outputs"].add(row["output_sha256"])
    effect_pixels = _pixel_digest(textures._decode(asset.read_bytes(), asset.suffix.casefold()))
    if effect_pixels in state["content_outputs"]:
        raise ValueError(f"reused native output pixels: {route}")
    state["content_outputs"].add(effect_pixels)
    shutil.copyfile(asset, copied)
    state["changed"][route] = src
    return effect_pixels


def _stage_route(stage, raw_dir, baked_dir, route, row, ref, baseline, state):
    if route not in baseline or route in state["seen"]:
        raise ValueError(f"unknown or duplicated batch route: {route}")
    src = baseline[route]
    _check_routes(row, ref, src, state["prior"])
    raw_name = ref["file_name"]
    if Path(raw_name).name != raw_name or not bake.KEY.fullmatch(raw_name) or not raw_name.endswith(".png"):
        raise ValueError(f"invalid private reference name: {raw_name}")
    img = pack.checked_path(stage / "guide" / raw_name)
    pixels = _verify_png(img, ref)
    if state["raw_pixels"].get(pixels, route) != route or state["prior_refs"].get(ref["sha256"], route) != route:
        raise ValueError(f"reused generated reference pixels/bytes for a different asset: {route}")
    state["raw_pixels"][pixels] = route
    # Use durable source-path ID so two artists may name their input
    # leaf alike without overwriting or losing its exact bytes.
    stable_key = src["id"]
    if not pack._sha_shape(stable_key):
        raise ValueError("invalid source snapshot id")
    copied_name = stable_key + ".png"
    (raw_dir / copied_name).write_bytes(img.read_bytes())
    effect_pixels = ""
    if ref["status"] == "accepted":
        effect_pixels = _stage_accepted_asset(stage, baked_dir, route, row, src, state)
    state["seen"][route] = {
        "id": stable_key, "path": src["path"], "source_sha256": src["bytes_sha256"],
        "source_pixels_sha256": src.get("pixels_sha256", ""),
        "reference_sha256": ref["sha256"], "reference_pixels_sha256": pixels,
        "reference_file": copied_name, "output_sha256": row.get("output_sha256", ""),
        "output_pixels_sha256": effect_pixels, "result": ref["status"], "reason": row.get("reason", ""),
        "stage": stage.name, "reference_origin": ref.get("reference_origin") or "direct-tool-png",
    }
    state["ref_rows"].append(dict(ref, key=stable_key, file_name=copied_name))
    state["tex_rows"].append(row)


def _stage_receipts(stage, ev, stage_receipts):
    for path in (stage / "imagegen-prompts.json", ev / "first-party-receipts.json", ev / "imagegen-prompts.json"):
        if pack.file_status(path, missing=True):
            receipt = json.loads(pack.bounded_bytes(pack.checked_path(path), 4 << 20))
            stage_receipts.setdefault(stage.name, {})[path.name] = receipt


def _stage(inputs, raw_dir, baked_dir, evidence_dir, baseline, data):
    prior = {k: row for k, row in baseline.items() if row["prior_status"] == "prior-manifest-accepted"}
    # Historic Stage B only has SHA-256 of exact raw PNG bytes. Data from this
    # release additionally compares decoded pixels to catch metadata-only duplicates.
    state = {
        "prior": prior,
        "prior_refs": {r["prior_reference_sha256"]: k for k, r in baseline.items()
                       if r.get("prior_reference_sha256")},
        "prior_outputs": {r["prior_output_sha256"] for r in prior.values() if r.get("prior_output_sha256")},
        "raw_pixels": {r["prior_reference_pixels_sha256"]: k for k, r in baseline.items()
                       if r.get("prior_reference_pixels_sha256")},
        "content_outputs": {r["prior_output_pixels_sha256"] for r in prior.values()
                            if r.get("prior_output_pixels_sha256")},
        "changed": {}, "seen": {}, "tex_rows": [], "ref_rows": [],
    }
    stage_receipts, atlases = {}, {}
    for stage in inputs:
        stage = pack.checked_path(stage, directory=True)
        ev = stage / "evidence"
        tex = _keyed(inventory.read_csv(ev / "textures.csv"), "path", folded=True)
        refs = _keyed(inventory.read_csv(ev / "art-references.csv"), "path", folded=True)
        _stage_atlas_proof(stage, ev, raw_dir, data, baseline, atlases, refs)
        if tex.keys() != refs.keys():
            raise ValueError(f"every stage row needs matching generated provenance: {stage.name}")
        for route in sorted(tex):
            _stage_route(stage, raw_dir, baked_dir, route, tex[route], refs[route], baseline, state)
        _stage_receipts(stage, ev, stage_receipts)
    changed, seen = state["changed"], state["seen"]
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
    _save_csv(evidence_dir / "textures.csv", bake.TEXTURE_COLUMNS, state["tex_rows"])
    _save_csv(evidence_dir / "art-references.csv", bake.REF_COLUMNS, state["ref_rows"])
    if stage_receipts:
        _json(evidence_dir / "imagegen-prompts.json", stage_receipts)
    if atlases:
        _json(evidence_dir / coverage_atlas.EVIDENCE,
              {"format": "openmu-coverage-atlas-set-v1", "atlases": list(atlases.values())})
        checkpoint["real_atlas_responses"] = len(atlases)
        checkpoint["atlas_candidates"] = sum(len(proof["cells"]) for proof in atlases.values())
        checkpoint["accepted_atlas_paths"] = sum(r["result"] == "accepted" and
                                                 r["reference_origin"] == coverage_atlas.ORIGIN for r in seen.values())
    _json(evidence_dir / "coverage.json", checkpoint)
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
        checkpoint = _stage(inputs, refs, baked, evidence, baseline, data)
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


def _archived_evidence(manifest, scratch: Path):
    names = {"evidence/art-references.csv", "evidence/textures.csv", "evidence/coverage.json"}
    mpath, m = pack._read_manifest(manifest)
    for volume in m["packages"]:
        if volume["kind"] != "references":
            continue
        with zipfile.ZipFile(pack.checked_path(mpath.parent / volume["file"])) as arch:
            for expected in volume["entries"]:
                name = expected["path"]
                if name not in names:
                    continue
                with arch.open(name) as member:
                    raw = member.read(expected["bytes"] + 1)
                if pack.descriptor(raw, name) != expected:
                    raise ValueError(f"archived ledger evidence SHA/size drift: {name}")
                (scratch / Path(name).name).write_bytes(raw)
                names.remove(name)
    if names:
        raise ValueError(f"missing archived ledger evidence: {sorted(names)}")
    shutil.copyfile(mpath, scratch / "packages.json")
    return m


def _verify_released_atlases(manifest, data, baseline, evidence):
    rows = {
        ref["key"]
        for row, ref in evidence.values()
        if ref and ref.get("reference_origin") == coverage_atlas.ORIGIN
    }
    with_atlas_paths = {row["path"] for row, ref in evidence.values() if row.get("reference_status") == "rejected"}
    mp, m = pack._read_manifest(manifest)
    volumes = {x["path"]: (mp.parent / v["file"], x)
               for v in m["packages"] if v["kind"] == "references" for x in v["entries"]}

    def raw(name):
        arc, expected = volumes[name]
        with zipfile.ZipFile(arc) as z, z.open(name) as f:
            got = f.read(expected["bytes"] + 1)
        if pack.descriptor(got, name) != expected:
            raise ValueError(f"atlas proof member SHA-256 changed: {name}")
        return got

    metadata = "evidence/" + coverage_atlas.EVIDENCE
    if metadata not in volumes:
        if rows:
            raise ValueError("installed atlas references have no archived original evidence")
        return
    proofs = json.loads(raw(metadata))
    if proofs.get("format") != "openmu-coverage-atlas-set-v1":
        raise ValueError("released atlas set has wrong format")
    found = set()
    accepted = set()
    for proof in proofs["atlases"]:
        ids = coverage_atlas.certify(
            proof, raw("references/" + coverage_atlas.raw_member(proof)), data, baseline,
            lambda k: raw(f"references/{k}.png"),
        )
        if found & ids:
            raise ValueError("released atlas crop was counted more than once")
        found |= ids
        for cell in proof["cells"]:
            if cell["path"] not in with_atlas_paths:
                accepted.add(cell["id"])
    if rows != accepted:
        raise ValueError("archived atlas evidence differs from accepted ledger rows")


def advance(data: Path, ledger: Path, manifest: Path, client: Path, out: Path):
    """Apply the actual tested installation to a frozen inventory without rescanning BMDs."""
    x = json.loads(ledger.read_text(encoding="utf-8"))
    baseline = _baseline(x)
    data, client = pack.checked_path(data, directory=True), pack.checked_path(client, directory=True)
    data_in_game = pack.checked_path(client / "Data", directory=True)
    current = pack.checked_path(data_in_game / "HDCache" / "Rebuilt-v2", directory=True)
    out = out.absolute()
    pack.independent(out, data, client)
    if pack.file_status(out, missing=True):
        raise FileExistsError(f"preserve older ledgers: {out}")
    pack.verify(manifest)  # Full references and install ZIPs, digested before history update.
    before = sum(r["prior_status"] == "prior-manifest-accepted" for r in baseline.values())
    with tempfile.TemporaryDirectory(prefix=".coverage-ledger-", dir=out.parent) as temp:
        work = Path(temp)
        m = _archived_evidence(manifest, work)
        evidence = inventory.read_provenance(work)
        _verify_released_atlases(manifest, data, baseline, evidence)
        attempts_data = json.loads((work / "coverage.json").read_text(encoding="utf-8"))
        attempts = _keyed(attempts_data["attempts"], "path", folded=True)
        if set(evidence) != set(attempts):
            raise ValueError("candidate evidence and checkpoint route sets differ")
        originals = pack.asset_index(data_in_game)
        installed_paths = inventory.package_entries(m)
        if (before + m["assets"] > len(baseline)
                or m["assets"] != m["verified_evidence"]["imagegen_baked"]):
            raise ValueError("batch being applied is not a verified ImageGen-only install")
        for key, (row, ref) in evidence.items():
            source = baseline[key]
            native = bake._allowed(data, source["path"])
            raw = textures._read(native)
            if row["source_sha256"] != source["bytes_sha256"] or _digest(raw) != source["bytes_sha256"]:
                raise ValueError(f"immutable source disagrees with released batch: {key}")
            attempt = attempts[key]
            px = attempt.get("reference_pixels_sha256", "")
            if px and not pack._sha_shape(px):
                raise ValueError(f"malformed reference pixel proof: {key}")
            if ref is None:
                if source["prior_status"] != "prior-manifest-accepted":
                    source.update(prior_status=row["reference_status"], prior_reference_sha256=row["reference_sha256"],
                                  prior_reference_pixels_sha256=px)
                continue
            if source["prior_status"] == "prior-manifest-accepted":
                raise ValueError(f"previously credited result in a new-only batch: {key}")
            route = f"data/hdcache/rebuilt-v2/{key}.mhd"
            kind, mhd = installed_paths[route]
            limit = pack.LIMITS[pack.check_asset_key(key)] + pack.HEADER.size
            actual = pack.bounded_bytes(pack.checked_path(current / (key + ".mhd")), limit)
            if kind != "install" or _digest(actual) != mhd:
                raise ValueError(f"installed overlay differs from accepted archive: {key}")
            pack.validate_record(key, actual, originals)
            payload = actual[pack.HEADER.size:]
            if _digest(payload) != row["output_sha256"]:
                raise ValueError(f"native encoded payload disagrees with bake evidence: {key}")
            pixel_sha = _pixel_digest(textures._decode(payload, source["suffix"]))
            if attempt.get("output_pixels_sha256", pixel_sha) != pixel_sha:
                raise ValueError(f"native decoded pixels disagree with private checkpoint: {key}")
            source.update(prior_status="prior-manifest-accepted", prior_reference_sha256=ref["sha256"],
                          prior_reference_pixels_sha256=px, prior_output_sha256=row["output_sha256"],
                          prior_output_pixels_sha256=pixel_sha)
        after = sum(r["prior_status"] == "prior-manifest-accepted" for r in baseline.values())
        if after != before + m["assets"]:
            raise ValueError("verified install final coverage does not match before plus additions")
        summary = inventory.summarize(x["rows"])
        summary.update(target=GOAL, gap_to_target_under_legacy_diagnostic=max(
            0, GOAL - summary["legacy_source_candidate_union_prior"]))
        grouped = {}
        for row in x["rows"]:
            grouped.setdefault(row["domain"], []).append(row)
        x["summary"] = summary
        x["by_domain"] = {name: inventory.summarize(rows) for name, rows in grouped.items()}
        textures._atomic_write(out, json.dumps(x, indent=2, ensure_ascii=False).encode())
        return {"before": before, "verified_installed": m["assets"], "after": after, "remaining": GOAL - after}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ("data", "ledger", "out"):
        p.add_argument("--" + arg, type=Path, required=True)
    modes = p.add_mutually_exclusive_group(required=True)
    modes.add_argument("--input", type=Path, action="append")
    modes.add_argument("--advance-batch", type=Path, help="carry an actually installed batch into the next ledger")
    p.add_argument("--installed-client", type=Path)
    args = p.parse_args()
    try:
        if args.advance_batch:
            if not args.installed_client:
                raise ValueError("ledger advancement requires the test client with the matching installed batch")
            result = advance(args.data, args.ledger, args.advance_batch, args.installed_client, args.out)
        else:
            result = release(args.data, args.ledger, args.input, args.out)
    except (ValueError, OSError, KeyError, TypeError, zipfile.BadZipFile) as e:
        p.exit(2, f"Coverage release rejected: {e}\n")
    print(json.dumps({k: v for k, v in result.items() if k != "attempts"}, ensure_ascii=False))


if __name__ == "__main__":
    main()
