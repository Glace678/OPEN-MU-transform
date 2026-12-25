"""Derive texel coverage and excluded seams from original BMD UVs.

UVs sample the padded OpenGL bitmap, not the cropped OZJ/OZT image. Preserve
that contract for NPOT sources. Source mesh UVs are never modified.
"""

from __future__ import annotations

from collections import Counter, defaultdict
from dataclasses import dataclass, field
from itertools import pairwise
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import bmd
import coverage_bindings

# Windows uses the registered source extension/texture slot. A BMD texture
# name ends in .jpg/.tga even though the data file is wrapped .ozj/.ozt.
EXTENSIONS = {".jpg": ".ozj", ".jpeg": ".ozj", ".ozj": ".ozj", ".tga": ".ozt", ".ozt": ".ozt"}
MAX_REPEAT_CELLS = 64


@dataclass
class UvRecord:
    faces: list = field(default_factory=list)
    borders: set = field(default_factory=set)
    users: set = field(default_factory=set)
    needs_repeat_review: bool = False
    uncertain: bool = False


def _texture_name(raw):
    name = raw.split(b"\0", 1)[0].decode("latin-1").replace("\\", "/")
    if name.startswith("/") or any(x in ("", ".", "..") for x in name.split("/")):
        return None
    path = Path(name.casefold())
    ext = EXTENSIONS.get(path.suffix)
    return path.with_suffix(ext).as_posix() if ext is not None else None


def collect(data: Path, targets: set[str]) -> tuple[dict[str, UvRecord], dict]:
    """Collect existing same-domain routes and exact reviewed cross-domain slots."""
    out = defaultdict(UvRecord)
    per_directory = defaultdict(set)
    for key in targets:
        per_directory[key.split("/", 1)[0]].add(key)
    explicit = coverage_bindings.requested_bindings(targets)
    extra_domains = {key.split("/", 1)[0] for key in explicit}
    diagnostics = Counter()
    for domain in sorted(data.iterdir()):
        name = domain.name.casefold()
        if name not in per_directory and name not in extra_domains:
            continue
        if not domain.is_dir() or domain.is_symlink():
            continue
        _collect_directory(domain, data, per_directory[name], explicit, out, diagnostics)
    for record in out.values():
        record.faces = sorted(set(record.faces))
    return dict(out), dict(diagnostics)


def _collect_directory(domain, data, wanted, explicit, out, diagnostics):
    resolved_data = data.resolve()
    for modelpath in sorted(domain.rglob("*")):
        if modelpath.suffix.casefold() != ".bmd" or modelpath.is_symlink() or not modelpath.is_file():
            continue
        if not modelpath.resolve().is_relative_to(resolved_data):
            continue
        if any(parent.is_symlink() for parent in modelpath.parents if parent != data and data in parent.parents):
            continue
        path = modelpath.relative_to(data).as_posix()
        cross = explicit.get(path.casefold())
        if not wanted and not cross:
            continue
        diagnostics["models_seen"] += 1
        try:
            model = bmd.load(modelpath)
        except (OSError, ValueError, bmd.BMDError):
            diagnostics["models_unparsed"] += 1
            continue
        if wanted:
            _collect_model_routes(model, modelpath, data, domain.name.casefold(), wanted, out)
        if cross and _collect_explicit_route(model, path, cross, out):
            diagnostics["reviewed_cross_domain_models"] += 1


def _collect_explicit_route(model, modelpath, binding, out):
    if binding.slot >= len(model.meshes):
        return False
    slot = model.meshes[binding.slot].texture_name.split(b"\0", 1)[0]
    if slot.lower() != binding.slot_filename.lower():
        return False
    record = defaultdict(UvRecord)
    for mesh in model.meshes:
        if mesh.texture == binding.slot and mesh.faces:
            _accumulate_uv_faces(mesh, {binding.route}, modelpath, record)
    found = record.get(binding.route)
    if found is None or found.needs_repeat_review or found.uncertain or not found.faces:
        # This review only certifies unit-square UVs. Do not guess whether a
        # changed model should be repeated or where its safe atlas region lies.
        return False
    dest = out[binding.route]
    dest.users.update(found.users)
    dest.faces.extend(found.faces)
    dest.borders.update(found.borders)
    return True


def _collect_model_routes(
    model: bmd.Model,
    modelpath: Path,
    data: Path,
    domain: str,
    wanted: set[str],
    out: dict[str, UvRecord],
) -> None:
    for mesh in model.meshes:
        if not mesh.faces or not (0 <= mesh.texture < len(model.meshes)):
            continue
        name = _texture_name(model.meshes[mesh.texture].texture_name)
        if not name:
            continue
        # Models use the caller-supplied texture folder; nested source
        # models may be loaded with either nested or domain-level path.
        base = modelpath.parent.relative_to(data).as_posix().casefold()
        paths = {base + "/" + name, domain + "/" + name} & wanted
        if not paths:
            continue
        _accumulate_uv_faces(mesh, paths, modelpath.relative_to(data).as_posix(), out)


def _accumulate_uv_faces(
    mesh: bmd.Mesh,
    paths: set[str],
    relpath: str,
    out: dict[str, UvRecord],
) -> None:
    edges = Counter()
    polys = set()
    large = False
    mixed = False
    for face in mesh.faces:
        uv = tuple(tuple(round(p, 7) for p in mesh.uvs[i]) for i in face.uvs)
        if len(uv) not in (3, 4):
            continue
        lo, hi = [math.floor(min(p[a] for p in uv)) for a in (0, 1)], [
            math.ceil(max(p[a] for p in uv)) for a in (0, 1)
        ]
        outside = any(any(x < -0.00001 or x > 1.00001 for x in p) for p in uv)
        mixed |= outside
        if max(1, hi[0] - lo[0]) * max(1, hi[1] - lo[1]) > MAX_REPEAT_CELLS:
            large = True
            continue
        polys.add(uv)
        for a, b in pairwise((*uv, uv[0])):
            if a != b:
                edges[tuple(sorted((a, b)))] += 1
    for key in paths:
        record = out[key]
        record.users.add(relpath)
        record.borders.update(e for e, n in edges.items() if n == 1)
        record.faces.extend(polys)
        record.needs_repeat_review |= mixed
        record.uncertain |= large


def pot(size: tuple[int, int]) -> tuple[int, int]:
    return tuple(1 << (n - 1).bit_length() for n in size)


def _copies(polygon, repeat):
    if not repeat:
        yield polygon
        return
    xs, ys = zip(*polygon)
    for y in range(math.floor(min(ys)), max(math.ceil(max(ys)), math.floor(min(ys)) + 1)):
        for x in range(math.floor(min(xs)), max(math.ceil(max(xs)), math.floor(min(xs)) + 1)):
            yield tuple((u - x, v - y) for u, v in polygon)


def mask(record: UvRecord, size: tuple[int, int], *, repeat: bool = False, margin: int = 2) -> np.ndarray:
    """A whole source texel guard plus bilinear inset prevents seam bleed."""
    width, height = size
    pw, ph = pot(size)
    boundary = Image.new("L", size)
    sampled = np.zeros((height, width), dtype=np.uint8)
    cut = ImageDraw.Draw(boundary)
    for face in record.faces:
        for poly in _copies(face, repeat):
            coords = [(u * pw - 0.5, v * ph - 0.5) for u, v in poly]
            for i in range(1, len(coords) - 1):
                _rasterize_texel_triangle(sampled, coords[0], coords[i], coords[i + 1])
    live = Image.fromarray(sampled)
    for edge in record.borders:
        for side in _copies(edge, repeat):
            cut.line([(round(u * pw - 0.5), round(v * ph - 0.5)) for u, v in side], fill=255)
    margin = min(margin, (min(width, height) - 1) // 2)
    if margin > 0:
        live = live.filter(ImageFilter.MinFilter(2 * margin + 1))
        boundary = boundary.filter(ImageFilter.MaxFilter(2 * margin + 1))
    return (np.asarray(live) > 0) & (np.asarray(boundary) == 0)


def _rasterize_texel_triangle(
    sampled: np.ndarray,
    a: tuple[float, float],
    b: tuple[float, float],
    c: tuple[float, float],
) -> None:
    height, width = sampled.shape
    (ax, ay), (bx, by), (cx, cy) = a, b, c
    det = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
    if abs(det) < 1.0e-10:
        return
    lx = max(0, math.ceil(min(ax, bx, cx)))
    rx = min(width - 1, math.floor(max(ax, bx, cx)))
    ly = max(0, math.ceil(min(ay, by, cy)))
    ry = min(height - 1, math.floor(max(ay, by, cy)))
    if lx > rx or ly > ry:
        return
    y, x = np.ogrid[ly : ry + 1, lx : rx + 1]
    v = ((x - ax) * (cy - ay) - (y - ay) * (cx - ax)) / det
    w = ((bx - ax) * (y - ay) - (by - ay) * (x - ax)) / det
    # Coverage is sampled at the texel center, not rounded
    # vertices plus a whole rasterized pixel outside an island.
    sampled[ly : ry + 1, lx : rx + 1][(v >= 0) & (w >= 0) & (v + w <= 1)] = 255
