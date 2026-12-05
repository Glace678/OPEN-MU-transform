"""Read-only audit of original-vs-remastered bytes (not the generation report)."""

from __future__ import annotations

from collections.abc import Iterable, Sequence

import argparse
from collections import defaultdict
from dataclasses import dataclass
from functools import cache
import hashlib
import io
import json
import math
from pathlib import Path, PurePosixPath
import re
import struct
import sys

import numpy as np
from PIL import Image, JpegImagePlugin

import bmd
import textures

GROUPS = {"player", "monster", "npc"}
EXTENSIONS = {".bmd", ".ozj", ".ozt"}
PART = re.compile(
    r"(?:(?:cw_|hdk_|t_)?(?:helm|armor|pant|glove|boot)(?:class|male(?:test)?|elfc?|monk)"
    r"|maskhelmmale|hair|face|robe)[0-9]+\Z"
)
LOCK_MONSTER = {"monster52": {1}, "monster70": {2, 4}, "monster63": {2}}
LOCK_PLAYER = {"pantmale19": {2}, "pantmale20": {3}, "pantmale23": {2}}
WIDE_LIMIT = 0.0075
EDGE_LIMIT = 0.035
CREASE = math.cos(math.radians(57))
AUTHORED = math.cos(math.radians(35))


def assert_that(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def inventory(root: Path) -> tuple[dict[str, str], dict[str, str]]:
    assert_that(root.is_dir() and not root.is_symlink(), f"invalid Data root: {root}")
    directories = {}
    found = {}
    for path in sorted(root.iterdir()):
        category = path.name.casefold()
        if category not in GROUPS:
            continue
        assert_that(path.is_dir() and not path.is_symlink(), f"invalid category: {path}")
        assert_that(category not in directories, f"case-colliding categories: {path}")
        directories[category] = path.name
        for child in sorted(path.rglob("*")):
            assert_that(not child.is_symlink(), f"symlink in category: {child}")
            if child.suffix.casefold() not in EXTENSIONS:
                continue
            assert_that(child.is_file(), f"not a regular asset: {child}")
            rel = child.relative_to(root).as_posix()
            folded = rel.casefold()
            assert_that(folded not in found, f"case-colliding assets: {found.get(folded)} and {rel}")
            found[folded] = rel
    return directories, found


def name_for_pilot(raw: str) -> str:
    rel = PurePosixPath(raw)
    assert_that(
        raw == rel.as_posix()
        and len(rel.parts) >= 2
        and rel.parts[0].casefold() in GROUPS
        and rel.suffix.casefold() in EXTENSIONS
        and ".." not in rel.parts
        and "\\" not in raw,
        f"invalid pilot path: {raw}",
    )
    return rel.as_posix()


def edge(a: int, b: int) -> tuple[int, int]:
    return min(a, b), max(a, b)


def vec_sub(a: bmd.Vec3, b: bmd.Vec3) -> bmd.Vec3:
    return tuple(x - y for x, y in zip(a, b))


def dot(a: bmd.Vec3, b: bmd.Vec3) -> float:
    return sum(x * y for x, y in zip(a, b))


def cross(a: bmd.Vec3, b: bmd.Vec3) -> bmd.Vec3:
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a: bmd.Vec3) -> bmd.Vec3:
    length = math.hypot(*a)
    return tuple(v / length for v in a) if length else (0.0, 0.0, 0.0)


def area(points: Sequence[bmd.Vec3], face: Sequence[int]) -> bmd.Vec3:
    a, b, c = (points[i] for i in face)
    return cross(vec_sub(b, a), vec_sub(c, a))


def bounds(points: Sequence[bmd.Vec3]) -> tuple[tuple[float, float], ...]:
    if not points:
        return ()
    return tuple((min(p[i] for p in points), max(p[i] for p in points)) for i in range(3))


def box_size(box: Iterable[tuple[float, float]]) -> float:
    return math.hypot(*(hi - lo for lo, hi in box))


def f32(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def face_corners(face: bmd.Face) -> tuple[tuple[int, int, int], ...]:
    return tuple(zip(face.vertices, face.normals, face.uvs))


def triangulate(mesh: bmd.Mesh) -> list:
    result = []
    for face in mesh.faces:
        corners = face_corners(face)
        result.append(corners[:3])
        if face.polygon == 4:
            result.append((corners[0], corners[2], corners[3]))
    return result


# Explicit corner permutations; 0..2 are original, 3..5 are midpoint IDs.
# Independent table, not the production mesher's template or manifest.
PATTERNS = (
    ((0, 1, 2),),
    ((0, 3, 2), (3, 1, 2)),
    ((1, 4, 0), (4, 2, 0)),
    ((2, 0, 4), (0, 3, 4), (4, 3, 1)),
    ((2, 5, 1), (5, 0, 1)),
    ((1, 2, 3), (2, 5, 3), (3, 5, 0)),
    ((0, 1, 5), (1, 4, 5), (5, 4, 2)),
    ((0, 3, 5), (3, 1, 4), (5, 4, 2), (3, 4, 5)),
)


def face_match(
    parent: Sequence, children: Sequence, original_count: int, known_edges: dict, owners: dict
) -> tuple[int, dict, dict]:
    """Find one subdivision of this parent, sharing the same edge ID globally."""
    for pattern in PATTERNS:
        if len(children) < len(pattern):
            continue
        slots = _match_pattern_slots(parent, pattern, children, original_count)
        if slots is None:
            continue
        valid = True
        claim = {}
        owned_vertices = {}
        for i in range(3):
            e = edge(parent[i][0], parent[(i + 1) % 3][0])
            midpoint = slots[3 + i]
            if e in known_edges and known_edges[e] != midpoint:
                valid = False
                break
            if midpoint is None:
                claim[e] = None
                continue
            vertex_id = midpoint[0]
            if owners.get(vertex_id, e) != e or owned_vertices.get(vertex_id, e) != e:
                valid = False
                break
            owned_vertices[vertex_id] = e
            claim[e] = midpoint
        if valid:
            return len(pattern), claim, owned_vertices
    raise ValueError("output does not preserve face winding, corners, UVs, and shared edge topology")


def _match_pattern_slots(
    parent: Sequence, pattern: Sequence, children: Sequence, original_count: int
) -> list | None:
    slots = list(parent) + [None, None, None]
    for expected, observed in zip(pattern, children):
        for slot, value in zip(expected, observed):
            previous = slots[slot]
            if previous is not None and previous != value:
                return None
            if previous is None and value[0] < original_count:
                return None
            if previous is None:
                slots[slot] = value
    return slots


def mesh_contract(old: bmd.Mesh, new: bmd.Mesh, palette: Sequence[bmd.Matrix], locked: bool) -> dict:
    assert_that(
        (old.texture, old.texture_name) == (new.texture, new.texture_name), "mesh material slot/name changed"
    )
    nv, nn, nu = len(old.vertices), len(old.normals), len(old.uvs)
    assert_that(
        (old.vertices, old.normals, old.uvs) == (new.vertices[:nv], new.normals[:nn], new.uvs[:nu]),
        "original vertex/normal/UV arrays changed",
    )
    old_faces = triangulate(old)
    new_faces = [face_corners(face) for face in new.faces]
    assert_that(all(len(face) == 3 for face in new_faces), "output contains a non-triangle face")
    assert_that(
        len(old_faces) <= len(new_faces) <= max(len(old_faces), bmd.MAX_SHADOW_FACES),
        "mesh triangle count exceeds original or fallback budget",
    )
    assert_that(len(new.vertices) <= max(nv, 8000), "mesh exceeds original or 8000 vertex budget")
    if locked:
        assert_that(old == new, "procedural mesh must not be changed")

    rest = _measure_rest_geometry(old, new, palette)
    ancestry = _prove_face_ancestry(old_faces, new_faces, old, new, rest)
    max_error = _measure_midpoint_errors(old, new, rest, ancestry)
    return {
        "faces_before": len(old.faces),
        "triangles_equivalent_before": len(old_faces),
        "triangles_after": len(new.faces),
        "vertices_before": nv,
        "vertices_after": len(new.vertices),
        "split_edges": len(ancestry.owners),
        "rest_bounds_max_delta": rest.jitter,
        "max_new_vertex_local_delta": max_error,
        "procedural_mesh_locked": bool(locked),
    }


@dataclass(frozen=True)
class _RestGeometry:
    old_points: list[bmd.Vec3]
    new_points: list[bmd.Vec3]
    diagonal: float
    jitter: float


def _measure_rest_geometry(
    old: bmd.Mesh,
    new: bmd.Mesh,
    palette: Sequence[bmd.Matrix],
) -> _RestGeometry:
    old_rest = [bmd.transform_point(palette[v.node], v.position) for v in old.vertices]
    new_rest = [bmd.transform_point(palette[v.node], v.position) for v in new.vertices]
    diagonal = box_size(bounds(old_rest))
    old_local = defaultdict(list)
    new_local = defaultdict(list)
    for v in old.vertices:
        old_local[v.node].append(v.position)
    for v in new.vertices:
        new_local[v.node].append(v.position)
    assert_that(
        {k: bounds(v) for k, v in old_local.items()} == {k: bounds(v) for k, v in new_local.items()},
        "bone-local bounding boxes changed",
    )
    # In world rest space, an allowed curved midpoint can push a rotated axis
    # slightly, hence bound it by the independently measured curvature envelope.
    old_box, new_box = bounds(old_rest), bounds(new_rest)
    jitter = max((abs(a - b) for ax, bx in zip(old_box, new_box) for a, b in zip(ax, bx)), default=0.0)
    assert_that(jitter <= diagonal * WIDE_LIMIT + max(diagonal, 1.0) * 1e-6, "rest bounding box envelope changed")

    return _RestGeometry(old_rest, new_rest, diagonal, jitter)


@dataclass(frozen=True)
class _FaceAncestry:
    claims: dict
    owners: dict
    adjacent: dict


def _prove_face_ancestry(
    old_faces: list,
    new_faces: list,
    old: bmd.Mesh,
    new: bmd.Mesh,
    rest: _RestGeometry,
) -> _FaceAncestry:
    nv, nn, nu = len(old.vertices), len(old.normals), len(old.uvs)
    old_rest, new_rest = rest.old_points, rest.new_points
    claims, owners, adjacent = {}, {}, defaultdict(list)
    cursor = 0
    for parent in old_faces:
        consumed, claim, owned_vertices = face_match(parent, new_faces[cursor : cursor + 4], nv, claims, owners)
        claims.update(claim)
        owners.update(owned_vertices)
        parent_ids = tuple(x[0] for x in parent)
        parent_area = area(old_rest, parent_ids)
        assert_that(math.hypot(*parent_area) > 0.0, "original contains a degenerate rest triangle")
        assert_that(
            all(
                dot(parent_area, area(new_rest, tuple(x[0] for x in child))) > 0.014 * dot(parent_area, parent_area)
                for child in new_faces[cursor : cursor + consumed]
            ),
            "child triangle is degenerate, inverted, or outside retained surface",
        )
        for i in range(3):
            a, b = parent[i], parent[(i + 1) % 3]
            e = edge(a[0], b[0])
            if claim[e] is not None:
                adjacent[e].append((a, b, parent_ids, unit(parent_area)))
        cursor += consumed
    assert_that(cursor == len(new_faces), "output added faces not embedded in any source face")
    assert_that(set(owners) == set(range(nv, len(new.vertices))), "unused or unaccounted new vertices")
    assert_that(
        {claim[1] for claim in claims.values() if claim is not None} == set(range(nn, len(new.normals)))
        and {claim[2] for claim in claims.values() if claim is not None} == set(range(nu, len(new.uvs)))
        and len(new.vertices) - nv == len(new.normals) - nn == len(new.uvs) - nu,
        "new UV or normal is missing, duplicated, or not embedded",
    )

    return _FaceAncestry(claims, owners, adjacent)


def _measure_midpoint_errors(
    old: bmd.Mesh,
    new: bmd.Mesh,
    rest: _RestGeometry,
    ancestry: _FaceAncestry,
) -> float:
    nn, nu = len(old.normals), len(old.uvs)
    claims, adjacent = ancestry.claims, ancestry.adjacent
    old_rest, diagonal = rest.old_points, rest.diagonal
    max_error = 0.0
    for e, (vi, ni, ui) in ((e, x) for e, x in claims.items() if x is not None):
        a, b = e
        v, n = new.vertices[vi], new.normals[ni]
        assert_that(
            ni >= nn
            and ui >= nu
            and n.node == v.node
            and n.bind_vertex == vi
            and abs(math.hypot(*n.normal) - 1.0) < 1.2e-5,
            "new normal uses inconsistent skin/layout",
        )
        assert_that(len(adjacent[e]) == 2, "split on an open or nonmanifold edge")
        (c0, d0, ids0, dir0), (c1, d1, ids1, dir1) = adjacent[e]
        assert_that(
            c0[0] == d1[0] and d0[0] == c1[0] and dot(dir0, dir1) >= CREASE - 1e-6, "split a hard/winding edge"
        )
        assert_that(all(old.vertices[i].node == v.node for i in (*ids0, *ids1)), "split across a rigid joint")
        for left, right in ((c0, d1), (d0, c1)):
            assert_that(old.uvs[left[2]] == old.uvs[right[2]], "split an authored UV seam")
            ln, rn = old.normals[left[1]], old.normals[right[1]]
            assert_that(
                ln.node == rn.node == v.node and dot(unit(ln.normal), unit(rn.normal)) >= AUTHORED - 1e-6,
                "split an authored normal crease",
            )
        expected_uv = tuple(f32((x + y) / 2) for x, y in zip(old.uvs[c0[2]], old.uvs[d0[2]]))
        assert_that(new.uvs[ui] == expected_uv, "new UV not at original edge interpolation")
        local_mid = tuple((x + y) / 2 for x, y in zip(old.vertices[a].position, old.vertices[b].position))
        rounding = max(1.0, math.hypot(*old_rest[a]), math.hypot(*old_rest[b])) * 1e-6
        err = math.dist(local_mid, v.position)
        assert_that(
            err <= min(math.dist(old_rest[a], old_rest[b]) * EDGE_LIMIT, diagonal * WIDE_LIMIT) + rounding,
            "new vertex beyond measured curvature envelope",
        )
        max_error = max(max_error, err)
    return max_error


def bmd_contract(
    original: Path, converted: Path, external_model: tuple[bmd.Model, str] | None, palette_cache: dict, rel: str
) -> dict:
    old, new = bmd.load(original), bmd.load(converted)
    assert_that(
        (old.version, old.name, len(old.meshes), len(old.bones), len(old.actions))
        == (new.version, new.name, len(new.meshes), len(new.bones), len(new.actions))
        and old.skeleton_bytes == new.skeleton_bytes
        and old.file_trailer == new.file_trailer,
        "BMD header, exact bone/action bytes or preserved trailer changed",
    )
    nodes = {v.node for m in old.meshes for v in (*m.vertices, *m.normals)}
    rel = PurePosixPath(rel)
    group, stem = rel.parent.name.casefold(), rel.stem.casefold()
    needs_external = (group == "player" and bool(PART.fullmatch(stem))) or any(i >= len(old.bones) for i in nodes)
    if needs_external:
        assert_that(external_model is not None, "the original Data/Player/Player.bmd palette is required")
    anim = external_model[0] if needs_external else old
    assert_that(
        all(i < len(anim.bones) and not anim.bones[i].dummy for i in nodes),
        "active vertex references absent/dummy bone",
    )
    palette = bmd.pose(anim)
    digest = external_model[1] if needs_external else hashlib.sha256(anim.skeleton_bytes).hexdigest()
    if digest not in palette_cache:
        checked, max_norm = 0, 1.0
        for ai, action in enumerate(anim.actions):
            for frame in range(action.key_count):
                matrices = bmd.pose(anim, ai, frame)
                norm_bound = _rigid_palette_norm_bound(matrices, anim.bones)
                max_norm = max(max_norm, norm_bound)
                checked += 1
        palette_cache[digest] = (checked, max_norm)
    checked, max_norm = palette_cache[digest]
    locked = LOCK_PLAYER.get(stem, set()) if group == "player" else set()
    number = stem.removeprefix("monster")
    if group == "monster" and number.isascii() and number.isdecimal() and len(number) <= 10:
        locked = LOCK_MONSTER.get(f"monster{int(number)}", set())
    items = [mesh_contract(a, b, palette, i in locked) for i, (a, b) in enumerate(zip(old.meshes, new.meshes))]
    before = sum(m["triangles_equivalent_before"] for m in items)
    after = sum(m["triangles_after"] for m in items)
    assert_that(after <= max(before, bmd.MAX_SHADOW_FACES), "cumulative model shadow budget exceeded")
    bmd.validate_output(new, skeleton=anim if needs_external else None)
    return {
        "kind": "bmd",
        "version": old.version,
        "actions": len(old.actions),
        "bones": len(old.bones),
        "skeleton_sha256": digest,
        "external_skeleton": needs_external,
        "keyframes_verified": checked,
        "all_pose_vertex_delta_bound": max((m["max_new_vertex_local_delta"] for m in items), default=0.0)
        * max_norm,
        "meshes": items,
        "triangles_equivalent_before": before,
        "triangles_after": after,
    }


def _rigid_palette_norm_bound(matrices: list[bmd.Matrix], bones: Sequence[bmd.Bone]) -> float:
    max_norm = 1.0
    for matrix, bone in zip(matrices, bones):
        if bone.dummy:
            continue
        residual = max(abs(dot(matrix[x][:3], matrix[y][:3]) - (x == y)) for x in range(3) for y in range(3))
        assert_that(residual <= 1e-4, "keyframe palette is not a rigid isometry")
        max_norm = max(max_norm, math.sqrt(1 + 3 * residual))
    return max_norm


def pot(x: int) -> int:
    return 1 << (x - 1).bit_length()


@cache
def jpeg_quality_95_tables() -> dict[int, list[int]]:
    buffer = io.BytesIO()
    Image.new("RGB", (8, 8)).save(buffer, "JPEG", quality=95, subsampling=0)
    with Image.open(io.BytesIO(buffer.getvalue())) as image:
        return image.quantization


def texture_contract(original: Path, converted: Path, max_size: int) -> dict:
    before, after = textures._read(original), textures._read(converted)
    suffix = original.suffix.casefold()
    changed = before != after
    src = textures._decode(before, suffix)
    out = textures._decode(after, suffix, canonical=changed)
    width, height = src.size
    ow, oh = out.size
    factor = ow // width
    assert_that(
        src.mode == out.mode and len(out.getbands()) == (3 if suffix == ".ozj" else 4),
        "texture channel mode changed",
    )
    assert_that(
        factor in (1, 2, 4) and (ow, oh) == (width * factor, height * factor),
        "texture is not an equal integer 1x/2x/4x enlargement",
    )
    assert_that(
        all(pot(a) * factor == pot(b) <= max_size for a, b in zip(src.size, out.size)),
        "texture GPU padding/UV ratio or device budget changed",
    )
    assert_that(changed == (factor > 1), "unchanged resolution must preserve original bytes")
    n = 24 if suffix == ".ozj" else 4
    assert_that(before[:n] == after[:n], "texture binary wrapper changed")
    if suffix == ".ozt":
        assert_that(before[12:16] == after[12:16], "texture stored TGA origin changed")
    record = {
        "kind": suffix[1:],
        "components": len(out.getbands()),
        "before_size": list(src.size),
        "after_size": list(out.size),
        "gpu_size": list(map(pot, out.size)),
        "factor": factor,
        "wrapper_exact": True,
        "changed": changed,
    }
    if not changed:
        return record
    if suffix == ".ozj":
        _assert_rgb_jpeg_tables(after)
    native = np.asarray(src, dtype=np.float64)
    resized = np.asarray(out.resize(src.size, Image.Resampling.BOX), dtype=np.float64)
    pixels = np.asarray(out)
    if suffix == ".ozj":
        record.update(_rgb_color_invariants(native, resized, pixels, factor))
    else:
        record.update(_rgba_alpha_invariants(native, resized, pixels, factor))
    return record


def _assert_rgb_jpeg_tables(after: bytes) -> None:
    q95 = jpeg_quality_95_tables()
    with Image.open(io.BytesIO(after[24:]), formats=("JPEG",)) as observed:
        assert_that(
            JpegImagePlugin.get_sampling(observed) == 0
            and set(observed.quantization) == set(q95)
            and all(
                len(observed.quantization[i]) == len(table)
                and all(a <= b for a, b in zip(observed.quantization[i], table))
                for i, table in q95.items()
            ),
            "RGB JPEG must be 4:4:4 with quality >=95 tables",
        )


def _rgb_color_invariants(
    native: np.ndarray,
    resized: np.ndarray,
    pixels: np.ndarray,
    factor: int,
) -> dict:
    height, width = native.shape[:2]
    diff = resized - native
    bias = diff.mean(axis=(0, 1))
    mae = float(np.abs(diff).mean())
    assert_that(
        np.abs(bias).max() <= 2.0 + 1e-7 and mae <= 20.0,
        f"native RGB image statistics drifted (bias={bias.tolist()}, mae={mae:.3f})",
    )
    near_black = native.max(axis=2) <= 3
    padded = np.pad(near_black, 2, mode="edge")
    core = np.logical_and.reduce([padded[y : y + height, x : x + width] for y in range(5) for x in range(5)])
    peak = None
    if core.any() and native.max(axis=2).min() <= 1:
        peak = int(pixels.reshape(height, factor, width, factor, 3).max(axis=(1, 3, 4))[core].max())
        assert_that(peak <= 4, f"near-black additive cores became visible ({peak}/255)")
    return {"rgb_bias": bias.tolist(), "rgb_native_mae": mae, "black_core_peak": peak}


def _rgba_alpha_invariants(
    native: np.ndarray,
    resized: np.ndarray,
    pixels: np.ndarray,
    factor: int,
) -> dict:
    height, width = native.shape[:2]
    oh, ow = pixels.shape[:2]
    native_alpha = native[:, :, 3]
    new_alpha = pixels[:, :, 3]
    drift = abs(float(new_alpha.mean(dtype=np.float64)) - float(native_alpha.mean()))
    alpha_mae = float(np.abs(resized[:, :, 3] - native_alpha).mean())
    assert_that(
        drift <= 0.6 + 1e-7 and alpha_mae <= 20.0,
        f"alpha coverage drifted (global={drift:.3f}, local={alpha_mae:.3f})",
    )
    ink_before = (native[:, :, :3] * (native_alpha[:, :, None] / 255.0)).mean(axis=(0, 1))
    # Accumulate in small bands, avoiding a second HD float image.
    ink_sum = np.zeros(3)
    for y in range(0, oh, 64):
        chunk = pixels[y : y + 64]
        ink_sum += (chunk[:, :, :3] * (chunk[:, :, 3, None] / 255.0)).sum(axis=(0, 1))
    ink_delta = ink_sum / (ow * oh) - ink_before
    assert_that(np.abs(ink_delta).max() <= 0.8 + 1e-7, f"premultiplied color drifted ({ink_delta.tolist()})")
    # Fully transparent remote interiors must not gain positive coverage.
    invisible = native_alpha == 0
    padded = np.pad(invisible, 1, mode="edge")
    core = np.logical_and.reduce([padded[y : y + height, x : x + width] for y in range(3) for x in range(3)])
    leak = (
        int(new_alpha.reshape(height, factor, width, factor).max(axis=(1, 3))[core].max()) if core.any() else None
    )
    assert_that(leak is None or leak == 0, f"alpha leaked into the source transparent interior ({leak}/255)")
    return {
        "alpha_coverage_drift": drift,
        "alpha_native_mae": alpha_mae,
        "premultiplied_rgb_bias": ink_delta.tolist(),
        "transparent_core_peak": leak,
    }


def check(
    original: str | Path, remastered: str | Path, files: Iterable[str] | None = None, max_size: int = 4096
) -> dict:
    paths, errors, discovered = {}, [], {}
    report = {
        "schema": 1,
        "pilot": bool(files),
        "records": paths,
        "errors": errors,
        "native_loader": "not performed by this tool; use HdAssetProbe separately",
        "inventories": discovered,
    }
    original, remastered = Path(original), Path(remastered)
    try:
        assert_that(original.resolve() != remastered.resolve(), "original and remastered roots must differ")
        src_dirs, src = inventory(original)
        dst_dirs, dst = inventory(remastered)
        discovered.update({"original": len(src), "remastered": len(dst)})
        if files:
            chosen = [name_for_pilot(s) for s in files]
            assert_that(len(set(p.casefold() for p in chosen)) == len(chosen), "duplicate pilot file")
            keys = {p.casefold() for p in chosen}
            for p in chosen:
                if src.get(p.casefold()) != p:
                    errors.append(f"pilot source missing or case mismatch: {p}")
        else:
            keys = set(src) | set(dst)
            for group in sorted(GROUPS):
                if group not in src_dirs or group not in dst_dirs or src_dirs[group] != dst_dirs[group]:
                    errors.append(f"category missing or case mismatch: {group}")
                if not any(k.startswith(group + "/") and k.endswith(".bmd") for k in src):
                    errors.append(f"original category has no BMD asset: {group}")
                if not any(k.startswith(group + "/") and k.endswith((".ozj", ".ozt")) for k in src):
                    errors.append(f"original category has no OZJ/OZT asset: {group}")
            if not keys:
                errors.append("no actual source assets discovered")
        external_model = None
        if "player/player.bmd" in src:
            try:
                model = bmd.load(original / src["player/player.bmd"])
                external_model = (model, hashlib.sha256(model.skeleton_bytes).hexdigest())
            except (OSError, ValueError) as exc:
                errors.append(f"cannot load Player palette: {exc}")
        palette_cache = {}
        for key in sorted(keys):
            a, b = src.get(key), dst.get(key)
            if a is None or b is None or a != b:
                paths[a or b or key] = {
                    "status": "error",
                    "error": f"path missing or case mismatch: original={a}, remastered={b}",
                }
                continue
            try:
                m1, m2 = original / a, remastered / b
                if PurePosixPath(a).suffix.casefold() == ".bmd":
                    details = bmd_contract(m1, m2, external_model, palette_cache, a)
                else:
                    details = texture_contract(m1, m2, max_size)
                paths[a] = {
                    "status": "passed",
                    "original_bytes": m1.stat().st_size,
                    "remastered_bytes": m2.stat().st_size,
                    **details,
                }
            except (OSError, ValueError, OverflowError, struct.error) as exc:
                paths[a] = {"status": "error", "error": str(exc)}
        report["distinct_animation_palettes_verified"] = len(palette_cache)
    except (OSError, ValueError) as exc:
        errors.append(str(exc))
    report["passed"] = sum(x["status"] == "passed" for x in paths.values())
    report["failed"] = sum(x["status"] == "error" for x in paths.values()) + len(errors)
    report["ok"] = report["failed"] == 0 and report["passed"] > 0
    return report


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original", type=Path, required=True)
    parser.add_argument("--remastered", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--max-size", type=int, choices=(1024, 2048, 4096), default=4096)
    parser.add_argument(
        "--files",
        nargs="+",
        metavar="DATA_RELATIVE_PATH",
        help="require only the selected pilot assets; exact case, relative to Data",
    )
    args = parser.parse_args(argv)
    report = check(args.original, args.remastered, args.files, args.max_size)
    # Do not overwrite originals, outputs, or an existing report.
    target = args.report.resolve()
    if any(target.is_relative_to(p.resolve()) for p in (args.original, args.remastered)):
        parser.error("--report must be outside original/remastered asset roots")
    with args.report.open("x", encoding="utf-8") as handle:
        json.dump(report, handle, indent=2, ensure_ascii=False)
        handle.write("\n")
    print(f"Real asset contract: {report['passed']} passed, {report['failed']} failed ({args.report})")
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
