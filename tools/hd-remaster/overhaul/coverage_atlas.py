"""Certify four source-bound native crops of one untouched ImageGen atlas.

The tool return is always retained byte-for-byte. Crop files are only windows
of this raw RGB PNG; a crop is never described as a separate tool response.
This first policy supports opaque small square tiling artwork, not translucent,
additive, indexed, UI, model atlas or animated textures.
"""
from __future__ import annotations

import argparse
import io
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

import bake
import overhaul_package as pack
import textures

FORMAT = "openmu-imagegen-atlas-2x2-v1"
ORIGIN = "atlas-crop-v1"
EVIDENCE = "imagegen-atlases.json"
PROVIDER = "OpenAI built-in ImageGen"
LAYOUT = "openmu-imagegen-atlas-layout-2x2-v1"
RAW_NAME = "atlas-original.png"
PLAN_NAME = "atlas-source-layout.json"
PANELS = ((32, 32, 544, 544), (576, 32, 1088, 544),
          (32, 576, 544, 1088), (576, 576, 1088, 1088))
REFERENCE_SIDE = 1120


def _decode(raw, *, minimum=32):
    with Image.open(io.BytesIO(raw), formats=("PNG",)) as im:
        if (im.mode != "RGB" or im.width != im.height or not minimum <= im.width <= 4096
                or getattr(im, "n_frames", 1) != 1):
            raise ValueError("atlas or guide must be one square RGB PNG with verified resolution")
        im.verify()
    with Image.open(io.BytesIO(raw), formats=("PNG",)) as im:
        return im.copy()


def _key_mask(im):
    r, g, b = np.asarray(im, dtype=np.int16).transpose(2, 0, 1)
    return (r >= 180) & (b >= 180) & (g <= 100) & (r-g >= 100) & (b-g >= 100) & (np.abs(r-b) <= 95)


def _scale(side, point):
    return (point * side + REFERENCE_SIDE // 2) // REFERENCE_SIDE


def _check_gutters(key, side):
    # Markers certify actual panel placement; never search for a best-looking
    # crop in arbitrary coordinates. Sample the flat core of all six gutters.
    for before, after in ((6, 26), (550, 570), (1094, 1114)):
        a, b = _scale(side, before), _scale(side, after)
        mid = slice(_scale(side, 92), _scale(side, 1030))
        if min(np.mean(key[mid, a:b]), np.mean(key[a:b, mid])) < .98:
            raise ValueError("ImageGen changed a declared atlas gutter")


def _crop(image, key, panel):
    x1, y1, x2, y2 = (_scale(image.width, u) for u in panel)
    inset = int(key[y1:y2, x1:x2].any())
    box = (x1 + inset, y1 + inset, x2 - inset, y2 - inset)
    x1, y1, x2, y2 = box
    if x2 - x1 != y2 - y1 or x2 - x1 < 512 or key[y1:y2, x1:x2].any():
        raise ValueError("atlas panel is not a clean square without key color")
    return box, image.crop(box)


def _structure(im):
    small = im.convert("L").resize((48, 48), Image.Resampling.BOX).filter(ImageFilter.GaussianBlur(1.4))
    values = np.asarray(small, dtype=np.float64).ravel()
    values -= values.mean()
    length = float(np.linalg.norm(values))
    if length <= 1:
        raise ValueError("atlas cell lacks distinctive low-frequency source structure")
    return values / length


def _source(data, row):
    if (row.get("channels") != 3 or not row.get("tileable") or row.get("additive")
            or row.get("width") != row.get("height") or not 32 <= row["width"] <= 128
            or row.get("gate") != "source-structure-candidate" or not row.get("pixels_sha256")
            or not (row.get("literal_loadbitmap") or row.get("dynamic_route") or row.get("bmd_users"))):
        raise ValueError(f"original route is not a certified opaque atlas tile: {row['path']}")
    stock = textures._read(bake._allowed(data, row["path"]))
    if bake._sha(stock) != row["bytes_sha256"]:
        raise ValueError(f"atlas stock SHA-256 changed: {row['path']}")
    im = textures._decode(stock, row["suffix"])
    if im.mode != "RGB" or im.size != (row["width"], row["height"]) or _key_mask(im).any():
        raise ValueError(f"original tile layout or key color changed: {row['path']}")
    return _structure(im.resize((512, 512), Image.Resampling.NEAREST))


def raw_member(proof):
    sha = proof["raw_sha256"]
    if not pack._sha_shape(sha):
        raise ValueError("atlas SHA-256 is malformed")
    return f"atlases/{sha}.png"


def certify(proof, raw, data, baseline, read_guide):
    """Return exact source IDs of authenticated guides; raise on any drift."""
    if proof.get("format") != FORMAT or proof.get("provider") != PROVIDER:
        raise ValueError("atlas has no first-party provider attestation")
    if not pack._sha_shape(proof.get("source_atlas_sha256")):
        raise ValueError("atlas is missing its input contact sheet identity")
    if bake._sha(raw) != proof.get("raw_sha256") or len(raw) != proof.get("raw_bytes"):
        raise ValueError("original ImageGen atlas SHA-256/size changed")
    image = _decode(raw, minimum=REFERENCE_SIDE)
    if list(image.size) != proof.get("raw_size"):
        raise ValueError("original ImageGen atlas dimensions changed")
    keys = _key_mask(image)
    _check_gutters(keys, image.width)
    cells = proof["cells"]
    if not isinstance(cells, list) or len(cells) != len(PANELS):
        raise ValueError("a 2×2 atlas must map four distinct original assets")
    rows = []
    for cell, panel in zip(cells, PANELS):
        row = baseline.get(cell["path"].casefold())
        if (row is None or row["path"] != cell["path"] or row["id"] != cell["id"]
                or row["bytes_sha256"] != cell["source_sha256"] or list(panel) != cell["source_rect"]):
            raise ValueError("atlas cell has no exact frozen source/path/slot binding")
        rows.append(row)
    if len({r.get("pixels_sha256") for r in rows}) != len(rows):
        raise ValueError("same original content cannot occupy two cells in one atlas")
    source_features = [_source(data, r) for r in rows]
    for i, (cell, panel) in enumerate(zip(cells, PANELS)):
        box, crop = _crop(image, keys, panel)
        if list(box) != cell["crop_rect"]:
            raise ValueError("recorded atlas crop geometry differs from the raw PNG")
        crop_features = _structure(crop)
        scores = [float(src @ crop_features) for src in source_features]
        best_other = max(x for j, x in enumerate(scores) if i != j)
        if scores[i] < .60 or scores[i] - best_other < .20:
            raise ValueError(f"ambiguous or swapped atlas material: {cell['path']}")
        guide = read_guide(cell["id"])
        if bake._sha(guide) != cell["crop_sha256"]:
            raise ValueError("atlas crop SHA-256 differs from the baked reference")
        derived = _decode(guide, minimum=512)
        if derived.size != crop.size or derived.tobytes() != crop.tobytes():
            raise ValueError("guide bytes are not pixels of the authenticated ImageGen crop")
    return {row["id"] for row in rows}


def load_stage(stage, data, baseline):
    proof = json.loads(pack.bounded_bytes(
        pack.checked_path(stage / "evidence" / EVIDENCE), 1 << 20))
    raw = pack.bounded_bytes(pack.checked_path(stage / RAW_NAME), pack.MAX_AUXILIARY)

    def read_guide(key):
        return pack.bounded_bytes(pack.checked_path(stage / "guide" / (key + ".png")), pack.MAX_AUXILIARY)

    return proof, raw, certify(proof, raw, data, baseline, read_guide)


def _write_json(path, obj):
    payload = (json.dumps(obj, ensure_ascii=False, indent=2) + "\n").encode()
    with path.open("xb") as stream:
        stream.write(payload)


def prepare(stage, data, baseline, paths):
    """Stage an exact grid using known original source routes; no tool calls."""
    if len(paths) != len(PANELS) or len({p.casefold() for p in paths}) != len(PANELS):
        raise ValueError("choose four different original route paths in reading order")
    source_plan = json.loads(pack.bounded_bytes(pack.checked_path(stage / "source-plan.json"), 1 << 20))
    canvas = Image.new("RGB", (REFERENCE_SIDE, REFERENCE_SIDE), "#ff00ff")
    cells, content, signatures = [], set(), []
    for path, panel in zip(paths, PANELS):
        row = baseline[path.casefold()]
        signature = _source(data, row)
        if any(float(other @ signature) >= .60 for other in signatures):
            raise ValueError(f"too similar to another planned atlas material: {path}")
        signatures.append(signature)
        identity, key = row["pixels_sha256"], row["id"]
        plan = source_plan[key]
        if path != plan["path"] or plan["source_sha256"] != row["bytes_sha256"] or identity in content:
            raise ValueError("original source-plan or unique content identity changed")
        content.add(identity)
        stock = textures._read(bake._allowed(data, path))
        source = textures._decode(stock, row["suffix"])
        canvas.paste(source.resize((512, 512), Image.Resampling.NEAREST), panel)
        cells.append({"id": key, "path": path, "source_sha256": row["bytes_sha256"], "source_rect": list(panel)})
    if set(source_plan) != {c["id"] for c in cells}:
        raise ValueError("atlas contact sheet must match the exact four-item source plan")
    with (stage / "atlas-reference.png").open("xb") as stream:
        canvas.save(stream, format="PNG")
    layout = {"format": LAYOUT, "source_atlas_sha256": pack.digest_file(stage / "atlas-reference.png"),
              "cells": cells}
    _write_json(stage / PLAN_NAME, layout)
    return layout


def split(stage, data, baseline, raw_receipt_path):
    """Write reproducible crop guides after the exact first-party output is saved."""
    source = json.loads(pack.bounded_bytes(pack.checked_path(stage / PLAN_NAME), 1 << 20))
    receipt = json.loads(pack.bounded_bytes(pack.checked_path(raw_receipt_path), 1 << 20))
    source_hash = pack.digest_file(pack.checked_path(stage / "atlas-reference.png"))
    if (source.get("format") != LAYOUT or source.get("source_atlas_sha256") != source_hash
            or receipt.get("source_atlas_sha256") != source_hash or receipt.get("provider") != PROVIDER):
        raise ValueError("tool receipt is not for the prepared source atlas")
    raw = pack.bounded_bytes(pack.checked_path(stage / RAW_NAME), pack.MAX_AUXILIARY)
    image = _decode(raw, minimum=REFERENCE_SIDE)
    keys = _key_mask(image)
    _check_gutters(keys, image.width)
    cells, guides = [], {}
    for cell, panel in zip(source["cells"], PANELS):
        box, crop = _crop(image, keys, panel)
        pix = io.BytesIO()
        crop.save(pix, format="PNG")
        payload = pix.getvalue()
        guides[cell["id"]] = payload
        cells.append(cell | {"crop_rect": list(box), "crop_sha256": bake._sha(payload)})
    proof = receipt | {"format": FORMAT, "cells": cells}
    certify(proof, raw, data, baseline, guides.__getitem__)
    plan = json.loads(pack.bounded_bytes(pack.checked_path(stage / "source-plan.json"), 1 << 20))
    if set(plan) != {cell["id"] for cell in cells}:
        raise ValueError("source-plan.json ids differ from certified atlas cells")
    for row in plan.values():
        row.update(reference_origin=ORIGIN, tool_provenance=PROVIDER)
    for key, payload in guides.items():
        with (stage / "guide" / (key + ".png")).open("xb") as f:
            f.write(payload)
    _write_json(stage / "bake-plan.json", plan)
    _write_json(stage / "evidence" / EVIDENCE, proof)
    return len(cells)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--stage", type=Path, required=True)
    p.add_argument("--data", type=Path, required=True)
    p.add_argument("--ledger", type=Path, required=True)
    mode = p.add_mutually_exclusive_group(required=True)
    mode.add_argument("--prepare", nargs=4, metavar="ROUTE")
    mode.add_argument("--split", type=Path, metavar="RAW_RECEIPT")
    args = p.parse_args()
    try:
        from coverage_batch import _baseline
        data = pack.checked_path(args.data, directory=True)
        stage = pack.checked_path(args.stage, directory=True)
        pack.independent(stage, data)
        ledger = json.loads(args.ledger.read_text(encoding="utf-8"))
        baseline = _baseline(ledger)
        result = (
            prepare(stage, data, baseline, args.prepare)
            if args.prepare
            else split(stage, data, baseline, args.split)
        )
        print(json.dumps(result, ensure_ascii=False))
    except (ValueError, OSError, TypeError, KeyError) as exc:
        p.exit(2, f"Coverage atlas rejected: {exc}\n")


if __name__ == "__main__":
    main()
