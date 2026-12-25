#!/usr/bin/env python3
"""Bake private artist references to verified native MU texture containers."""
from __future__ import annotations

from collections.abc import Sequence
from contextlib import closing

import argparse
from collections import Counter
import csv
import hashlib
import io
from functools import lru_cache
import json
from math import gcd
import os
from pathlib import Path, PurePosixPath
import re
import sqlite3
import sys
import tempfile

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import textures
import coverage_routes
import retouch
import uv

DOMAINS = re.compile(
    r"(?i)^(player|npc|monster|item|interface|logo|skill|effect|(?:world|object)(?:[1-9]|[1-9][0-9]))$"
)
KEY = re.compile(r"^[A-Za-z0-9_.-]+$")
TEXTURE_COLUMNS = [
    "path",
    "status",
    "method",
    "source_width",
    "source_height",
    "output_width",
    "output_height",
    "source_sha256",
    "output_sha256",
    "reference_sha256",
    "tileable",
    "additive",
    "reference_status",
    "guide_layout",
    "registration_mode",
    "uv_models",
    "uv_interior_fraction",
    "registered_tiles",
    "max_registration_offset_native",
    "best_holdout_corr",
    "lowest_accepted_holdout_corr",
    "native_mean_rgb_error",
    "native_rgb_p95",
    "native_max_rgb_bias",
    "alpha_coverage_drift",
    "matte_decontaminated_pixels",
    "source_texel_anchor",
    "effective_generated_pixels",
    "effective_generated_mae",
    "tile_c0",
    "tile_c1",
    "additive_black_peak",
    "additive_black_pixels",
    "additive_light_loss",
    "additive_decode",
    "reason",
]
REF_COLUMNS = [
    "key",
    "path",
    "status",
    "sha256",
    "file_name",
    "width",
    "height",
    "tool_provenance",
    "reference_origin",
    "guide_layout",
    "baked_output_sha256",
    "reason",
]


def _allowed(root, path, *, create=False):
    if not isinstance(path, str) or "\\" in path or ":" in path or not path.isascii():
        raise ValueError(f"unsafe asset path {path!r}")
    p = PurePosixPath(path)
    if len(p.parts) < 2 or not DOMAINS.fullmatch(p.parts[0]) or path != p.as_posix() or ".." in p.parts:
        raise ValueError(f"bad art domain or relative path {path!r}")
    if p.suffix.lower() not in {".ozj", ".ozt"}:
        raise ValueError(f"unsupported native extension {p.suffix!r}")
    chosen = root.joinpath(*p.parts)
    if chosen.resolve() != chosen.absolute():
        raise ValueError(f"linked source or destination blocked: {path!r}")
    if not create and not chosen.is_file():
        raise ValueError(f"original asset not present: {path!r}")
    return chosen


def _sha(data):
    return hashlib.sha256(data).hexdigest()


def _reference(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError("reference absent or replaced by link")
    with path.open("rb") as f:
        raw = f.read(64 * 1024 * 1024 + 1)
    if len(raw) > 64 * 1024 * 1024:
        raise ValueError("image reference exceeds read budget")
    with Image.open(io.BytesIO(raw), formats=("PNG", "JPEG", "WEBP")) as im:
        if min(im.size) < 32 or max(im.size) > 4096 or getattr(im, "n_frames", 1) != 1:
            raise ValueError("reference must be a single 32..4096 pixel RGB(A) image")
        return im.convert("RGB"), _sha(raw)


def _project_guide(source, guide, layout):
    if layout == "source-aspect":
        return guide
    if layout != "source-squeezed-square" or max(guide.size) > 1.02 * min(guide.size):
        raise ValueError("declared square reference layout requires a square canvas")
    # Explicit inverse of the whole-image affine applied to the source before
    # generation. Do not infer a crop from candidate shapes, remove padding,
    # or resize the original UV atlas. The untouched generator PNG remains
    # the SHA-bound reference and registration still has to pass.
    sw, sh = source.size
    common = gcd(sw, sh)
    unit_w, unit_h = sw // common, sh // common
    per_unit = min(guide.width // unit_w, guide.height // unit_h)
    if per_unit < common:
        raise ValueError("declared guide projection would be smaller than original")
    return guide.resize((unit_w * per_unit, unit_h * per_unit), Image.Resampling.LANCZOS)


def _anchor_texel_averages(source, base, scale):
    """Correct the reconstruction of sharp UI texels without changing layout."""
    h, w = source.height, source.width
    native = np.asarray(source, dtype=np.float32)
    result = np.array(base, dtype=np.uint8)
    pixels = result[:, :, :3].astype(np.float32).reshape(h, scale, w, scale, 3)
    window = np.sin((np.arange(scale, dtype=np.float32) + 0.5) * (np.pi / scale)) ** 2
    weight = np.outer(window, window)
    weight /= weight.mean()
    weight = weight[None, :, None, :, None]
    if source.mode == "RGBA":
        # Leave RGB at/beside all partially transparent texels to alpha
        # matting, and never touch the original upscaled alpha plane.
        opaque = (native[:, :, 3] == 255) & np.all(result[:, :, 3].reshape(h, scale, w, scale) == 255, axis=(1, 3))
        weight = weight * opaque[:, None, :, None, None]
    for _ in range(3):
        delta = native[:, :, :3] - pixels.mean(axis=(1, 3))
        pixels = np.clip(pixels + delta[:, None, :, None, :] * weight, 0, 255)
    result[:, :, :3] = np.rint(pixels).astype(np.uint8).reshape(h * scale, w * scale, 3)
    return Image.fromarray(result)


def _scale_for(size, requested, max_side):
    scale = requested
    while max(uv.pot(tuple(n * scale for n in size))) > max_side and scale > 1:
        scale //= 2
    if scale == 1:
        raise ValueError("source already too large for genuinely higher-resolution replacement")
    return scale


def _metric(source, baked):
    th, tw = baked.shape[:2]
    h, w = source.height, source.width
    old = np.asarray(source).astype(np.float32)
    block = baked.reshape(h, th // h, w, tw // w, -1).mean(axis=(1, 3), dtype=np.float32)
    weight = (old[:, :, 3] / 255.0) if source.mode == "RGBA" else np.ones((h, w), np.float32)
    delta = block[:, :, :3] - old[:, :, :3]
    total = max(1.0, weight.sum())
    mean_err = float((np.abs(delta).mean(2) * weight).sum() / total)
    bias = float(np.max(np.abs((delta * weight[:, :, None]).sum((0, 1)) / total)))
    mask = weight >= 0.85
    p95 = float(np.percentile(np.abs(delta[mask]), 95)) if mask.any() else 0.0
    return {
        "native_mean_rgb_error": round(mean_err, 4),
        "native_max_rgb_bias": round(bias, 4),
        "native_rgb_p95": round(p95, 4),
        "alpha_coverage_drift": (
            round(float(abs(block[:, :, 3].mean() - old[:, :, 3].mean())), 4) if source.mode == "RGBA" else ""
        ),
    }


def _write_csv(path, columns, rows):
    f = io.StringIO(newline="")
    w = csv.DictWriter(f, fieldnames=columns, extrasaction="ignore")
    w.writeheader()
    w.writerows(rows)
    textures._atomic_write(path, f.getvalue().encode("utf-8"))


def _plan(data, path, all_textures):
    raw = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(raw, dict):
        raise ValueError("plan must be an object keyed by reference filename stem")
    seen = set()
    out = {}
    for key, item in raw.items():
        if not isinstance(key, str) or not KEY.fullmatch(key) or key in (".", ".."):
            raise ValueError(f"bad reference key {key!r}")
        if not isinstance(item, dict):
            raise ValueError(f"bad plan record {key!r}")
        path = item.get("path")
        _allowed(data, path)
        if item.get("guide_layout", "source-aspect") not in ("source-aspect", "source-squeezed-square"):
            raise ValueError(f"bad declared guide layout for {key!r}")
        if item.get("reference_origin", "") not in ("", "direct-tool-png", "atlas-crop-v1"):
            raise ValueError(f"bad reference origin for {key!r}")
        if "source_texel_anchor" in item and not isinstance(item["source_texel_anchor"], bool):
            raise ValueError(f"source_texel_anchor must be a boolean for {key!r}")
        if path.casefold() in seen:
            raise ValueError(f"duplicate case-insensitive route {path!r}")
        seen.add(path.casefold())
        out[key] = item
    if all_textures:
        for p in sorted(data.rglob("*")):
            if not p.is_file() or p.suffix.lower() not in (".ozj", ".ozt"):
                continue
            rel = p.relative_to(data).as_posix()
            if not DOMAINS.fullmatch(p.relative_to(data).parts[0]) or rel.casefold() in seen:
                continue
            _allowed(data, rel)
            seen.add(rel.casefold())
            out["baseline-" + _sha(rel.encode())[:16]] = {"path": rel, "baseline_only": True}
    return out


def _reference_path(root, key):
    return root / (key + ".png")


@lru_cache(maxsize=1)
def _explicit_repeat_routes():
    """Literal LoadBitmap(... GL_REPEAT) call sites in the shipped client.

    Dynamic map-name tiles and model-space out-of-range UVs are handled
    separately. Explicit art-plan flags can cover additional dynamic routes.
    """
    code = Path(__file__).resolve().parents[3] / "MuMain" / "src" / "source"
    sites = (code / "Engine/Object/ZzzOpenData.cpp", code / "World/MapInfra/MapManager.cpp")
    result = set()
    pattern = re.compile(r'LoadBitmap\(L"([^"\n]+)"\s*,[^();]{0,320}?\bGL_REPEAT\b', re.I)
    for p in sites:
        if not p.is_file():
            continue
        raw = re.sub(r"//[^\n]*|/\*[\s\S]*?\*/", "", p.read_text(encoding="utf-8", errors="replace"))
        for name in pattern.findall(raw):
            path = uv._texture_name(name.replace("\\\\", "/").encode("latin-1", errors="replace"))
            if path is not None and "/" in path:
                result.add(path)
    return result


def _material_policy(item, path, record):
    route = coverage_routes.exact_route(path, record)
    if route:
        return coverage_routes.material_flags(route, item)
    if path.casefold() in coverage_routes.ROUTES:
        raise ValueError("new BMD consumer invalidates audited fixed rectangle; review the binding")
    folder = path.split("/", 1)[0].casefold()
    stem = Path(path).stem
    # Explicit declarations override defaults where the same files have both
    # blend routes. Skill/Effect RGB is conservative: require black proof, or
    # opt out for a specifically verified opaque source.
    additive = item.get("additive")
    if additive is None:
        flag = stem.split("_", 1)[-1] if "_" in stem else ""
        additive = folder in ("skill", "effect") or (
            0 < len(flag) <= 4 and "R" in flag and set(flag) <= set("RHSN")
        )
    tile = item.get("tileable")
    if tile is None:
        tile = (
            path.casefold() in _explicit_repeat_routes()
            or (folder.startswith("world") and bool(re.match(r"(?i)^(?:alpha|ext)?tile", stem)))
            or (folder.startswith("object") and record is not None and record.needs_repeat_review)
        )
    if not isinstance(additive, bool) or not isinstance(tile, bool):
        raise ValueError("tileable/additive declarations must be boolean")
    if item.get("additive") is True and not path.lower().endswith(".ozj"):
        raise ValueError("explicit additive requires an OZJ/RGB texture")
    return additive and path.lower().endswith(".ozj"), tile


def _priority(item, record):
    part = PurePosixPath(item["path"])
    domain = part.parts[0].casefold()
    name = part.stem.casefold()
    if domain in ("interface", "logo") or (domain == "player" and re.search(r"face|head|hair", name)):
        role, visual = "face-or-interface", 5
    elif domain == "npc":
        role, visual = "npc-closeup", 5
    elif domain.startswith("world"):
        role, visual = "scenery-repeat", 5
    elif domain in ("player", "monster", "item"):
        role, visual = "equipment-or-creature", 4
    else:
        role, visual = "environment-or-effect", 3
    override = item.get("visual_priority", visual)
    if type(override) is not int or not 1 <= override <= 5:
        raise ValueError("visual_priority must be an integer from 1..5")
    size = item.get("size")
    resolution = 0
    if isinstance(size, (list, tuple)) and len(size) == 2 and all(type(v) is int and v > 0 for v in size):
        largest_dimension_px = max(size)
        if largest_dimension_px <= 64:
            resolution = 3
        elif largest_dimension_px <= 128:
            resolution = 2
        elif largest_dimension_px <= 256:
            resolution = 1
    users = len(record.users) if record else 0
    reuse = min(7, int(np.log2(1 + users) * 2))
    return {
        "path": item["path"],
        "role": role,
        "visual_priority": override,
        "native_size_priority": resolution,
        "known_bmd_users": users,
        "reuse_priority": reuse,
        "queue_score": override * 10 + resolution + reuse,
    }


def _finish(image, original, ext, black, tile):
    if tile:
        image = retouch.periodic(image)
    return retouch.encode(image, original, ext, black=black, tile=tile)


def _anchored_base(source, target, ext, additive):
    if ext == ".ozt":
        return textures._rgba_image(np.asarray(source), target)
    baseline = textures._rgb_image(np.asarray(source), target, refine=False)
    if additive or _metric(source, np.asarray(baseline))["native_mean_rgb_error"] <= 5.0:
        return baseline
    # Bilinear enlargements smear some dark/gold boundaries enough to fail a
    # native round-trip even with no artist input. A bounded cubic backoff
    # improves source reconstruction without new hues, bleed or sharpening
    # overshoot; the bound comes from the four original interpolation taps.
    rgb = np.asarray(source)
    dw, dh = target
    w, h = source.size
    raw = np.asarray(source.resize(target, Image.Resampling.BICUBIC)).copy()
    x = np.floor((np.arange(dw) + 0.5) * w / dw - 0.5).astype(np.intp)
    x0, x1 = x.clip(0, w - 1), (x + 1).clip(0, w - 1)
    y = np.floor((np.arange(dh) + 0.5) * h / dh - 0.5).astype(np.intp)
    y0, y1 = y.clip(0, h - 1), (y + 1).clip(0, h - 1)
    for first in range(0, dh, 64):
        end = min(dh, first + 64)
        yb, yt = y0[first:end, None], y1[first:end, None]
        a, b, c, d = rgb[yb, x0], rgb[yb, x1], rgb[yt, x0], rgb[yt, x1]
        low = np.minimum(np.minimum(a, b), np.minimum(c, d))
        high = np.maximum(np.maximum(a, b), np.maximum(c, d))
        raw[first:end] = raw[first:end].clip(low, high)
    return Image.fromarray(raw)


def bake_one(
    data: Path,
    path: str,
    item: dict,
    original: bytes,
    guide: Image.Image | None,
    record: uv.UvRecord | None,
    args: argparse.Namespace,
) -> tuple[bytes, dict]:
    ext = Path(path).suffix.casefold()
    source = textures._decode(original, ext)
    additive, tile = _material_policy(item, path, record)
    route = coverage_routes.exact_route(path, record)
    # Eight HD texels per native texel align the native black-mask boundaries
    # with independent RGB JPEG blocks. Fall back to a smaller legal scale
    # only if both decoders and the emissive-energy gate still certify it.
    request = item.get("scale", max(args.scale, 8) if additive else args.scale)
    if request not in (2, 4, 8, 16):
        raise ValueError("scale must be 2, 4, 8 or 16")
    scale = _scale_for(source.size, request, args.max_side)
    target = tuple(n * scale for n in source.size)
    if route:
        coverage_routes.validate_layout(route, source, target, uv.pot)
    black = retouch.black_mask(source, scale) if additive else None
    before = _anchored_base(source, target, ext, additive)
    source_texel_anchor = item.get("source_texel_anchor", False)
    if source_texel_anchor:
        if path.split("/", 1)[0].casefold() != "interface" or additive or tile:
            raise ValueError("source texel anchoring is for non-additive/clamped Interface only")
        before = _anchor_texel_averages(source, before, scale)
    before, matte_count = retouch.matte(before, source, scale)
    out = {
        "source_width": source.width,
        "source_height": source.height,
        "output_width": target[0],
        "output_height": target[1],
        "additive": additive,
        "tileable": tile,
        "matte_decontaminated_pixels": matte_count,
        "source_texel_anchor": source_texel_anchor,
        "uv_models": len(record.users) if record else 0,
    }
    if args.strict_additive and additive:
        # Runtime receives the very same file format measured by this gate.
        retouch._turbo()
    if guide is not None:
        out["guide_layout"] = item.get("guide_layout", "source-aspect")
        guide = _project_guide(source, guide, out["guide_layout"])
        if record and record.faces and not record.uncertain:
            coverage = uv.mask(record, source.size, repeat=tile)
            out["registration_mode"] = "source-bmd-island-mask"
        elif route or path.split("/", 1)[0].casefold() in {"interface", "logo", "effect", "skill"} or tile:
            coverage = np.ones((source.height, source.width), bool)
            coverage[0, :] = coverage[-1, :] = False
            coverage[:, 0] = coverage[:, -1] = False
            out["registration_mode"] = route.identifier if route else "fixed-original-image-rectangle"
        else:
            raise ValueError("no authoritative original BMD UV islands for generated overlay")
        design, regs = retouch.merge(source, before, guide, coverage, scale)
        payload, decoded, verified = _finish(design, original, ext, black, tile)
        _, clean, _ = _finish(before, original, ext, black, tile)
        difference = np.abs(decoded[:, :, :3].astype(np.int16) - clean[:, :, :3].astype(np.int16)).max(axis=2)
        effective = int(np.count_nonzero(difference >= 2))
        average = float(difference.mean())
        if effective < max(32, difference.size // 1500) or average < 0.02:
            raise ValueError("generated detail not distinguishable after final codec")
        out.update(regs, effective_generated_pixels=effective, effective_generated_mae=round(average, 6))
    else:
        payload, decoded, verified = _finish(before, original, ext, black, tile)
    out.update(verified)
    out.update(_metric(source, decoded))
    if out["native_mean_rgb_error"] > (12 if tile else 5.5) or out["native_max_rgb_bias"] > (5 if tile else 2):
        raise ValueError("decoded native-resolution color anchoring drifted")
    if not tile and ext == ".ozt" and out["alpha_coverage_drift"] > 0.65:
        raise ValueError("decoded alpha balance drifted")
    return payload, out


UV_CACHE_SCHEMA = "openmu-hd-v2-uv-index-1"


def _uv_source_identity(data):
    """Content-address model bytes and the texture route namespace, not mtimes."""
    h = hashlib.sha256()
    targets = set()

    def bind(value):
        if isinstance(value, str):
            value = value.encode("utf-8")
        h.update(len(value).to_bytes(8, "little"))
        h.update(value)

    bind(UV_CACHE_SCHEMA)
    bind(str(data))
    for module in (uv, uv.bmd, uv.coverage_bindings):
        bind(Path(module.__file__).read_bytes())
    seen = set()
    for folder in sorted(data.iterdir()):
        if not DOMAINS.fullmatch(folder.name) or folder.is_symlink() or not folder.is_dir():
            continue
        for path in sorted(folder.rglob("*")):
            ext = path.suffix.casefold()
            if ext not in {".bmd", ".ozj", ".ozt"} or path.is_symlink() or not path.is_file():
                continue
            rel = path.relative_to(data).as_posix()
            key = rel.casefold()
            if key in seen:
                raise ValueError(f"ambiguous case-insensitive UV index route: {rel}")
            seen.add(key)
            bind(rel)
            if ext == ".bmd":
                with path.open("rb") as stream:
                    bind(hashlib.file_digest(stream, "sha256").digest())
            else:
                # Pixels are deliberately not part of this geometry-only index;
                # baking still reads and verifies each original texture independently.
                targets.add(key)
    return h.hexdigest(), targets


def _uv_record_payload(record):
    if record is None:
        return b"null"
    return json.dumps([record.faces, sorted(record.borders), sorted(record.users),
                       record.needs_repeat_review, record.uncertain],
                      separators=(",", ":"), allow_nan=False).encode("utf-8")


def _uv_record_decode(payload):
    raw = json.loads(payload)
    if raw is None:
        return None
    faces, borders, users, repeat, uncertain = raw
    return uv.UvRecord(faces=[tuple(map(tuple, face)) for face in faces],
                       borders={tuple(map(tuple, edge)) for edge in borders},
                       users=set(users), needs_repeat_review=repeat, uncertain=uncertain)


def _build_uv_cache(data, cache, identity, targets):
    records, diagnostics = uv.collect(data, targets)
    if _uv_source_identity(data) != (identity, targets):
        raise ValueError("original model/texture inventory changed during UV cache construction")
    cache.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(prefix=".uv-index-", suffix=".sqlite", dir=cache.parent)
    os.close(fd)
    tmp = Path(tmp_name)
    try:
        with closing(sqlite3.connect(tmp)) as conn:
            with conn:
                conn.execute("PRAGMA journal_mode=DELETE")
                conn.execute("CREATE TABLE meta (name TEXT PRIMARY KEY, value TEXT NOT NULL)")
                conn.execute(
                    "CREATE TABLE routes (route TEXT PRIMARY KEY, payload BLOB NOT NULL, sha256 TEXT NOT NULL)"
                )
                conn.executemany("INSERT INTO meta VALUES (?, ?)", [
                    ("schema", UV_CACHE_SCHEMA), ("source_identity", identity),
                    ("diagnostics", json.dumps(diagnostics, sort_keys=True)), ("route_count", str(len(targets))),
                ])
                def entries():
                    for key in sorted(targets):
                        payload = _uv_record_payload(records.get(key))
                        yield key, payload, _sha(payload)
                conn.executemany("INSERT INTO routes VALUES (?, ?, ?)", entries())
        os.replace(tmp, cache)
    finally:
        tmp.unlink(missing_ok=True)


def _collect_cached_uv(data, scan, cache, rebuild=False):
    """Open an explicitly selected trusted local cache or build it atomically."""
    data = Path(data).resolve()
    cache_path = Path(cache)
    if cache_path.is_symlink() or any(parent.is_symlink() for parent in cache_path.parents):
        raise ValueError("UV cache path must be unlinked and outside the original Data tree")
    cache = cache_path.resolve()
    if cache == data or data in cache.parents:
        raise ValueError("UV cache path must be unlinked and outside the original Data tree")
    identity, targets = _uv_source_identity(data)
    if not scan <= targets:
        raise ValueError("bake plan route absent from UV cache source inventory")
    mode = "reused"
    try:
        if rebuild or not cache.exists():
            _build_uv_cache(data, cache, identity, targets)
            mode = "built"
        if not cache.is_file():
            raise ValueError("UV cache is not a regular file")
        with closing(sqlite3.connect(cache.as_uri() + "?mode=ro", uri=True)) as conn:
            conn.execute("PRAGMA trusted_schema=OFF")
            meta = dict(conn.execute("SELECT name, value FROM meta"))
            if meta.get("schema") != UV_CACHE_SCHEMA:
                raise ValueError("UV cache schema mismatch; use --rebuild-uv-cache")
            if meta.get("source_identity") != identity:
                raise ValueError("UV cache source identity mismatch; use --rebuild-uv-cache")
            route_rows = conn.execute("SELECT count(*) FROM routes").fetchone()[0]
            if meta.get("route_count") != str(len(targets)) or route_rows != len(targets):
                raise ValueError("UV cache route inventory is incomplete; use --rebuild-uv-cache")
            records = {}
            for key in sorted(scan):
                row = conn.execute("SELECT payload, sha256 FROM routes WHERE route=?", (key,)).fetchone()
                if row is None or _sha(row[0]) != row[1]:
                    raise ValueError(f"UV cache record missing or checksum differs: {key}; use --rebuild-uv-cache")
                record = _uv_record_decode(row[0])
                if record is not None:
                    records[key] = record
            diagnostics = json.loads(meta["diagnostics"])
            diagnostics.update(uv_cache_mode=mode, uv_cache_routes=len(targets), uv_source_identity=identity)
            return records, diagnostics
    except (sqlite3.DatabaseError, KeyError, TypeError, json.JSONDecodeError) as exc:
        raise ValueError("invalid UV cache; use --rebuild-uv-cache") from exc


def main(argv: Sequence[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ("data", "plan", "references", "output", "evidence"):
        ap.add_argument("--" + name, type=Path, required=True)
    ap.add_argument("--scale", type=int, choices=(2, 4, 8, 16), default=4)
    ap.add_argument("--max-side", type=int, choices=(256, 512, 1024, 2048, 4096), default=2048)
    ap.add_argument("--baseline", action="store_true", help="emit separately classified deterministic fallbacks")
    ap.add_argument(
        "--all-textures", action="store_true", help="include whole eligible tree as candidate baseline (large)"
    )
    ap.add_argument("--inventory-only", action="store_true", help="write UV route evidence but do not bake")
    ap.add_argument(
        "--uv-cache", type=Path, help="read/build a private SQLite UV index for the entire original Data tree"
    )
    ap.add_argument(
        "--rebuild-uv-cache", action="store_true", help="explicitly replace an obsolete or corrupt UV cache"
    )
    ap.add_argument("--strict-additive", action="store_true", help=argparse.SUPPRESS)
    ap.add_argument(
        "--prune", action="store_true", help="remove failed/unselected planned files from this prior bake"
    )
    args = ap.parse_args(argv)
    if args.all_textures and not args.baseline:
        ap.error("--all-textures requires --baseline")
    if args.rebuild_uv_cache and args.uv_cache is None:
        ap.error("--rebuild-uv-cache requires --uv-cache")
    if args.uv_cache is not None:
        args.uv_cache = args.uv_cache.absolute()
    for d in ("data", "output", "references", "evidence"):
        setattr(args, d, getattr(args, d).resolve())
    if args.data == args.output or args.data in args.output.parents or args.output in args.data.parents:
        ap.error("original Data and baked roots must be distinct and nonnested")
    plan = _plan(args.data, args.plan, args.all_textures)
    try:
        records, diagnostics = _write_uv_inventory(args, plan)
    except (ValueError, OSError) as exc:
        if args.uv_cache is None:
            raise
        ap.error(str(exc))
    if args.inventory_only:
        return 0
    rows, reference_rows = [], []
    for key, item in plan.items():
        row, ref = _bake_entry(args, key, item, records)
        rows.append(row)
        if not item.get("baseline_only"):
            reference_rows.append(ref)
        print(f"{row['status']:7s} {row['method']:19s} {row['path']}: {row.get('reason','')}", flush=True)
    _write_bake_summary(args, plan, diagnostics, rows, reference_rows)
    return 0


def _write_uv_inventory(
    args: argparse.Namespace,
    plan: dict[str, dict],
) -> tuple[dict[str, uv.UvRecord], dict]:
    scan = {
        v["path"].casefold()
        for v in plan.values()
        if not v.get("baseline_only") or v["path"].split("/", 1)[0].casefold().startswith("object")
    }
    if args.uv_cache is None:
        records, diagnostics = uv.collect(args.data, scan)
    else:
        records, diagnostics = _collect_cached_uv(args.data, scan, args.uv_cache, args.rebuild_uv_cache)
    args.evidence.mkdir(parents=True, exist_ok=True)
    priority = [
        {"reference_key": k, **_priority(v, records.get(v["path"].casefold()))}
        for k, v in plan.items()
        if not v.get("baseline_only")
    ]
    priority.sort(key=lambda row: (-row["queue_score"], row["path"].casefold()))
    routes = {
        key: {
            "models": sorted(v.users),
            "polygons": len(v.faces),
            "seam_edges": len(v.borders),
            "repeat_uv": v.needs_repeat_review,
            "too_large_repeat": v.uncertain,
        }
        for key, v in sorted(records.items())
    }
    textures._atomic_write(
        args.evidence / "uv-coverage.json",
        (
            json.dumps({"statistics": diagnostics, "priority_matrix": priority, "routes": routes}, indent=2) + "\n"
        ).encode(),
    )
    print(
        json.dumps(
            {"statistics": diagnostics, "uv_routes": len(routes), "plan_count": len(plan)}, ensure_ascii=False
        ),
        flush=True,
    )
    return records, diagnostics


def _bake_entry(
    args: argparse.Namespace,
    key: str,
    item: dict,
    records: dict[str, uv.UvRecord],
) -> tuple[dict, dict]:
    path = item["path"]
    src = _allowed(args.data, path)
    dest = _allowed(args.output, path, create=True)
    ref_path = _reference_path(args.references, key)
    ref = {"key": key, "path": path, "status": "missing", "file_name": ref_path.name}
    row = {"path": path, "status": "skipped", "method": "original", "reference_status": "missing"}
    try:
        original = textures._read(src)
        expected = item.get("source_sha256")
        row["source_sha256"] = _sha(original)
        if expected and row["source_sha256"] != expected:
            raise ValueError("original hash differs from the image reference plan")
        guide = None
        if ref_path.exists():
            try:
                guide, fingerprint = _reference(ref_path)
                ref.update(
                    status="pending",
                    sha256=fingerprint,
                    width=guide.width,
                    height=guide.height,
                    guide_layout=item.get("guide_layout", "source-aspect"),
                    tool_provenance=item.get("tool_provenance", "unattested reference input"),
                    reference_origin=item.get("reference_origin", ""),
                )
                row["reference_sha256"] = fingerprint
            except (OSError, ValueError) as exc:
                ref.update(status="rejected", reason=str(exc))
        record = records.get(path.casefold())
        if guide is not None:
            try:
                payload, m = bake_one(args.data, path, item, original, guide, record, args)
                row.update(
                    m,
                    method=(
                        "imagegen-registered"
                        if ref["tool_provenance"] == "OpenAI built-in ImageGen"
                        else "reference-registered"
                    ),
                )
                ref.update(status="accepted", baked_output_sha256=_sha(payload))
            except (OSError, ValueError, TypeError) as exc:
                ref.update(status="rejected", reason=str(exc))
                guide = None
        if guide is None:
            if not args.baseline:
                raise ValueError(ref.get("reason", "no registered generated reference"))
            payload, m = bake_one(args.data, path, item, original, None, record, args)
            row.update(m, method="deterministic")
        textures._atomic_write(dest, payload)
        row.update(status="baked", output_sha256=_sha(payload))
    except (ValueError, OSError, TypeError) as exc:
        row["reason"] = str(exc)
        if args.prune and dest.is_file() and not dest.is_symlink():
            dest.unlink()
    if ref.get("status") == "pending":
        ref.update(status="rejected", reason=row.get("reason", "bake pending"))
    row["reference_status"] = ref["status"]
    if ref.get("reason") and not row.get("reason"):
        row["reason"] = ref["reason"]
    return row, ref


def _write_bake_summary(
    args: argparse.Namespace,
    plan: dict[str, dict],
    diagnostics: dict,
    rows: list[dict],
    reference_rows: list[dict],
) -> None:
    references = dict(Counter(r["status"] for r in reference_rows))
    result = {
        "reference_statuses": references,
        "by_domain": {},
        "uv_scan": diagnostics,
        "source_count": len(rows),
        "baked_count": sum(r["status"] == "baked" for r in rows),
        "tileable_certified": sum(r.get("tile_c0") == 0 and r.get("tile_c1") == 0 for r in rows),
        "additive_certified": sum(r.get("additive_black_peak") == 0 for r in rows),
        "imagegen_baked": sum(r["status"] == "baked" and r["method"] == "imagegen-registered" for r in rows),
    }
    for r in rows:
        table = result["by_domain"].setdefault(r["path"].split("/", 1)[0], {})
        key = r["method"] if r["status"] == "baked" else "skipped"
        table[key] = table.get(key, 0) + 1
    _write_csv(args.evidence / "textures.csv", TEXTURE_COLUMNS, rows)
    _write_csv(args.evidence / "art-references.csv", REF_COLUMNS, reference_rows)
    authored = {
        k: {
            field: item[field]
            for field in (
                "path",
                "source_sha256",
                "scale",
                "additive",
                "tileable",
                "tool_provenance",
                "reference_origin",
                "guide_layout",
                "source_texel_anchor",
            )
            if field in item
        }
        for k, item in plan.items()
        if not item.get("baseline_only")
    }
    recipe = {
        "schema": "openmu-hd-v2-bake-1",
        "scale_fallback": args.scale,
        "max_side": args.max_side,
        "baseline": args.baseline,
        "all_textures": args.all_textures,
        "plan": authored,
    }
    textures._atomic_write(
        args.evidence / "bake-summary.json", (json.dumps(recipe, ensure_ascii=False, indent=2) + "\n").encode()
    )
    textures._atomic_write(args.evidence / "texture-summary.json", (json.dumps(result, indent=2) + "\n").encode())
    print(json.dumps(result, ensure_ascii=False), flush=True)


if __name__ == "__main__":
    raise SystemExit(main())
