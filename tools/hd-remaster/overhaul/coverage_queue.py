#!/usr/bin/env python3
"""Select independent originals and prepare verified reference PNGs.

Does not request images or launch any workers. Each plan entry is one asset
that needs a legitimate first-party edit of the whole original. The narrow
certified RGB atlas workflow may group edits without relaxing this requirement.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import tempfile

from PIL import Image

import bake
import coverage_inventory as inv
import overhaul_package as pack
import textures

EXT = re.compile(r"(?i)(world|object)[0-9]+")
BASE_PROMPT = (
    "Edit this single original dark fantasy isometric game texture. Keep the original frame, "
    "placement of every feature and UV island, low-frequency color and lighting, hues, and outlines "
    "unchanged. Reconstruct only fine material detail at the exact same coordinates. Preserve "
    "the authored material and every edge, no borders, labels, motion, crop, rotation, new symbols, "
    "objects, contrast, dramatic light, outlines, or design changes. Orthographic flat texture, "
    "not a scene. Return the same whole square framing at least 1024 pixels on a side."
)


def select(ledger: dict, domains: set, prior_plans: list[dict], limit: int, *,
           by_content=True, exact: list[str] | None = None):
    if type(limit) is not int or not 1 <= limit <= 100:
        raise ValueError("an auditable queue selects between 1 and 100 original paths")
    rows = ledger["rows"]
    by_route = {r["route"]: r for r in rows}
    prior = {p["path"].casefold() for plan in prior_plans for p in plan.values()}
    prior |= {r["route"] for r in rows if r["prior_status"] == "prior-manifest-accepted"}
    pixels = {by_route[k].get("pixels_sha256") for k in prior if k in by_route}
    wanted = set(exact or ())
    if exact and len(wanted) != len(exact):
        raise ValueError("duplicate input exact paths")

    def priority(r):
        users = len(r["bmd_users"])
        d = EXT.fullmatch(r["domain"])
        d = d[1] if d else r["domain"]
        return (not bool(r["literal_loadbitmap"] or r["dynamic_route"] or users),
                max(r["width"], r["height"]) > 256, -min(users, 12),
                r["path"] if exact else (d, r["path"]))

    candidates = []
    for r in rows:
        d = EXT.fullmatch(r["domain"])
        d = d[1] if d else r["domain"]
        if r["route"] in prior or (domains and d not in domains and r["domain"] not in domains):
            continue
        if wanted and r["path"] not in wanted:
            continue
        if r["gate"] != "source-structure-candidate" or not r.get("pixels_sha256"):
            continue
        if not (r["literal_loadbitmap"] or r["dynamic_route"] or r["bmd_users"]):
            # The caller may not make a reachability claim without engine evidence.
            continue
        candidates.append(r)
    out = []
    for r in sorted(candidates, key=priority):
        px = r["pixels_sha256"]
        if by_content and px in pixels:
            continue
        pixels.add(px)
        out.append(r)
        if len(out) >= limit:
            break
    if wanted and {r["path"] for r in out} != wanted:
        raise ValueError(f"explicit assets are absent/ineligible/repeated: {sorted(wanted - {r['path'] for r in out})}")
    if not out:
        raise ValueError("no eligible independent source textures")
    return out


def _slot(r: dict, data: Path, guide_dir: Path):
    path = bake._allowed(data, r["path"])
    raw = textures._read(path)
    if inv.digest(raw) != r["bytes_sha256"] or inv.digest(r["route"].encode("ascii")) != r["id"]:
        raise ValueError(f"original Data or source ID changed: {r['path']}")
    im = textures._decode(raw, r["suffix"])
    if im.size != (r["width"], r["height"]):
        raise ValueError(f"original dimensions changed: {r['path']}")
    non_square = im.width != im.height
    requested_scale = min(16, max(4, 512 // max(im.size)))
    target = 512 if max(im.size) <= 128 else 1024
    if max(im.size) > target:
        target = max(im.size)
    if non_square:
        explicit_guide = im.resize((target, target), Image.Resampling.NEAREST)
    else:
        magnification = max(1, target // im.width)
        explicit_guide = im.resize((im.width * magnification, im.height * magnification), Image.Resampling.NEAREST)
    explicit_guide.save(guide_dir / (r["id"] + ".png"))
    prompt = BASE_PROMPT
    if non_square:
        prompt += " The guide was squeezed to square intentionally. Maintain the exact frame; it will be reversed."
    if im.mode == "RGBA":
        prompt += " Preserve original transparent and semi-transparent areas, boundaries, and embedded colors."
    if r["tileable"]:
        prompt += " Preserve repeat crossings along all four shared edges without seams."
    if r["additive"]:
        prompt += " Preserve the black transparent areas and original light intensity; keep pure black as pure black."
    scale = min((2, 4, 8, 16), key=lambda x: abs(requested_scale - x))
    if r["additive"]:
        scale = max(8, scale)
    plan = dict(path=r["path"], source_sha256=r["bytes_sha256"], size=list(im.size), scale=scale)
    if non_square:
        plan["guide_layout"] = "source-squeezed-square"
    prompt_record = dict(path=r["path"], guide=r["id"] + ".png",
                         supports_original_transparency=(im.mode == "RGBA"), prompt=prompt)
    return plan, prompt_record


def stage(data: Path, rows: list[dict], out: Path):
    data, out = pack.checked_path(data, directory=True), pack.fresh_directory(out)
    pack.independent(data, out)
    with tempfile.TemporaryDirectory(prefix=".coverage-queue-", dir=out.parent) as folder:
        inner = Path(folder) / "stage"
        inner.mkdir(mode=0o700)
        (inner / "sources").mkdir()
        for d in ("guide", "output", "evidence"):
            (inner / d).mkdir()
        plans, prompts = {}, {}
        for r in rows:
            plans[r["id"]], prompts[r["id"]] = _slot(r, data, inner / "sources")
        for name, obj in (("source-plan.json", plans), ("prompt-candidates.json", prompts)):
            (inner / name).write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        if pack.file_status(out, missing=True):
            raise FileExistsError(f"queue stage already exists: {out}")
        inner.rename(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for key in ("data", "ledger", "out"):
        ap.add_argument("--" + key, required=True, type=Path)
    ap.add_argument("--domain", action="append", default=[])
    ap.add_argument("--prior-plan", action="append", type=Path, default=[])
    ap.add_argument("--path", action="append", default=[])
    ap.add_argument("--allow-distinct-route-with-same-source-pixels", action="store_true")
    ap.add_argument("--limit", type=int, default=8)
    a = ap.parse_args()
    try:
        def load(p):
            return json.loads(p.read_text(encoding="utf-8"))
        rows = select(load(a.ledger), set(a.domain), [load(p) for p in a.prior_plan], a.limit,
                      by_content=not a.allow_distinct_route_with_same_source_pixels, exact=a.path)
        stage(a.data, rows, a.out)
    except (ValueError, OSError, KeyError, TypeError) as e:
        ap.exit(2, f"Coverage queue rejected: {e}\n")
    for r in rows:
        print(r["id"], r["path"])


if __name__ == "__main__":
    main()
