"""Conservative one-pass rigid-skin BMD refinement; execute with Blender 4.3.2.

Existing vertices are immutable, including all modular/UV/hard edges. An edge
can only split if both incident faces belong to the same rigid segment, use
the same UV coordinates at both ends, and have compatible corner normals.
No face is independently split across a shared edge.
"""

from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from collections.abc import Collection, Iterable, Iterator, Sequence
from dataclasses import dataclass, replace
import hashlib
import json
import re
import math
from pathlib import Path
import struct
import sys

# Blender's --python does not reliably insert the script directory in sys.path.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from mathutils import Matrix, Vector  # noqa: E402
import bmd  # noqa: E402

MAX_VERTICES = 8_000
MAX_NORMALS = 15_000
MAX_UVS = 32_767
MAX_TRIANGLE_GROWTH_FACTOR = 4
MAX_MONSTER_ID_DIGITS = 10
MAX_TRIANGLES = 15_000  # both per mesh and shared across shadow meshes
CREASE_COS = math.cos(math.radians(57))
AUTHORED_NORMAL_COS = math.cos(math.radians(35))
MIN_NORMAL = 1e-9
MIN_CHILD_ORIENTATION_RATIO = 0.015
DISPLACEMENT = 0.060
MAX_GLOBAL_DISPLACEMENT = 0.014
# ZzzObject.cpp (Queen Rainer, mesh 1) and GMHellas.cpp (Shriker,
# meshes 2/4): RENDER_WAVE phase depends on the original vertex index.
BUILTIN_WAVE_MESHES = {52: {1}, 70: {2, 4}}
# Magic Skeleton cloak uses the original edge graph as a cloth spring network.
BUILTIN_CLOTH_MESHES = {63: {2}}
PLAYER_CLOTH_MESHES = {'pantmale19': {2}, 'pantmale20': {3}, 'pantmale23': {2}}
PLAYER_PART = re.compile(
    r'(?:(?:cw_|hdk_|t_)?(?:helm|armor|pant|glove|boot)(?:class|male(?:test)?|elfc?|monk)'
    r'|maskhelmmale|hair|face|robe)[0-9]+\Z'
)
_PALETTE_CACHE = {}


def key(first_vertex: int, second_vertex: int) -> tuple[int, int]:
    return min(first_vertex, second_vertex), max(first_vertex, second_vertex)


def f32_tuple(values: Sequence[float]) -> tuple[float, ...]:
    layout = '<' + 'f' * len(values)
    packed = struct.pack(layout, *values)
    return struct.unpack(layout, packed)


def matrix34(matrix: bmd.Matrix) -> Matrix:
    return Matrix([*matrix, (0, 0, 0, 1)])


def triangle_area_vector(points: Sequence[Vector]) -> Vector:
    first_edge = points[1] - points[0]
    second_edge = points[2] - points[0]
    return first_edge.cross(second_edge)


def triangles(faces: Iterable[bmd.Face]) -> Iterator[bmd.Face]:
    for face in faces:
        if len(face.vertices) == 3:
            yield face
        elif len(face.vertices) == 4:
            for inds in ((0, 1, 2), (0, 2, 3)):
                yield bmd.Face(*(tuple(seq[i] for i in inds) for seq in (face.vertices, face.normals, face.uvs)))
        else:
            raise ValueError('unsupported BMD polygon count')


def templates(mask: Sequence[bool]) -> tuple[tuple[int, int, int], ...]:
    """Corners 0..2 and edge midpoints 3..5 (edges 01,12,20)."""
    if not any(mask):
        return ((0, 1, 2),)
    if all(mask):
        return ((0, 3, 5), (3, 1, 4), (5, 4, 2), (3, 4, 5))
    if sum(mask) == 1:
        i = mask.index(True)
        a, b, c = i, (i + 1) % 3, (i + 2) % 3
        return ((a, i + 3, c), (i + 3, b, c))
    i = mask.index(False)
    a, b, c = i, (i + 1) % 3, (i + 2) % 3
    y, z = b + 3, c + 3
    return ((a, b, z), (b, y, z), (z, y, c))


def _bounds(points):
    lows = tuple(min(p[i] for p in points) for i in range(3))
    highs = tuple(max(p[i] for p in points) for i in range(3))
    return lows, highs


def _local_bounds(vertices):
    groups = defaultdict(list)
    for v in vertices:
        groups[v.node].append(v.position)
    return {node: _bounds(points) for node, points in groups.items()}


def _choose_midpoint(rest, rest_normals, base, nidx, a, b, forward, inverse, bounds, diagonal):
    start, end = rest[a], rest[b]
    delta = end - start
    ta, tb = (rest_normals[k] for k in nidx)
    # Tangent-plane cubic Hermite, evaluated at parameter .5:
    # the difference of the two tangents is the offset from the chord.
    bias = (tb * delta.dot(tb) - ta * delta.dot(ta)) * 0.125
    limit = min(delta.length * DISPLACEMENT, diagonal * MAX_GLOBAL_DISPLACEMENT)
    if bias.length > limit:
        bias *= limit / bias.length
    mid = (start + end) * 0.5
    mid_local = Vector(tuple((x + y) * 0.5 for x, y in zip(base[a].position, base[b].position)))
    offset_local = inverse.to_3x3() @ bias
    lows, highs = bounds
    fraction = 1.0
    for axis in range(3):
        d, x = offset_local[axis], mid_local[axis]
        if d > 0:
            fraction = min(fraction, max(0.0, (highs[axis] - x) / d))
        elif d < 0:
            fraction = min(fraction, max(0.0, (lows[axis] - x) / d))
    # Clamping after rounding is essential because BMD writes float32.
    candidate = mid_local + offset_local * fraction
    position = tuple(max(lo, min(hi, x)) for lo, hi, x in zip(lows, highs, f32_tuple(candidate)))
    world = forward @ Vector(position)
    local_midpoint = tuple((x + y) * 0.5 for x, y in zip(base[a].position, base[b].position))
    # Prefer the larger of the two measurements. Blender's single precision
    # can hide very small displacement when the world has a large origin.
    error = max((world - mid).length, math.dist(position, local_midpoint))
    rounding = max(1.0, start.length, end.length) * 1e-6
    if not math.isfinite(error) or error > limit + rounding:
        raise ValueError('edge exceeded rest-space curvature envelope')
    midpoint_normal = (ta + tb).normalized()
    return position, world, midpoint_normal, error


def refine_mesh(
    mesh: bmd.Mesh,
    matrices: Sequence[bmd.Matrix],
    remaining: int,
) -> tuple[bmd.Mesh, dict[str, int | float | dict[str, int]]]:
    """Return (candidate, report); never move or delete an original vertex."""
    faces = list(triangles(mesh.faces))
    quad_count = len(faces) - len(mesh.faces)
    if len(faces) > MAX_TRIANGLES and quad_count:
        raise ValueError('quad triangulation exceeds per-mesh renderer budget')
    base = mesh.vertices
    if not faces:
        return mesh, {
            'before': 0,
            'after': 0,
            'split_edges': 0,
            'quads': 0,
            'max_rest_delta': 0.0,
            'rest_diagonal': 0.0,
            'locks': {},
        }
    forward = {}
    inverse = {}
    for n in sorted({v.node for v in base} | {n.node for n in mesh.normals}):
        forward[n] = matrix34(matrices[n])
        inverse[n] = forward[n].inverted()
    rest = [forward[v.node] @ Vector(v.position) for v in base]
    lows, highs = _bounds(rest)
    diagonal = math.dist(lows, highs)
    original_bounds = _local_bounds(base)
    # Endpoint-specific authored directions are used to detect UV/normal seams
    # and avoid rotating surfaces authored with discontinuous normals.
    normal_world = [(forward[n.node].to_3x3() @ Vector(n.normal)).normalized() for n in mesh.normals]
    pose = _RestPose(forward, inverse, rest, normal_world, original_bounds, diagonal)
    area_vectors = [triangle_area_vector([rest[x] for x in f.vertices]) for f in faces]
    if any(not math.isfinite(n.length_squared) or n.length_squared == 0 for n in area_vectors):
        raise ValueError('source contains degenerate rest triangles; not repaired implicitly')
    face_dirs = [area.normalized() for area in area_vectors]
    locks: Counter[str] = Counter()
    candidates = _find_eligible_edges(mesh, faces, pose, face_dirs, locks)
    selected = _choose_budgeted_splits(mesh, faces, remaining, pose, candidates, locks)
    _discard_folded_splits(faces, face_dirs, area_vectors, rest, selected, locks)
    new_vertices, new_normals, new_uvs, new_faces = _emit_split_geometry(mesh, faces, pose, selected)
    if _local_bounds(new_vertices) != original_bounds:
        raise ValueError('bone-local box changed')
    result = replace(mesh, vertices=new_vertices, normals=new_normals, uvs=new_uvs, faces=new_faces)
    return result, {
        'before': len(mesh.faces),
        'after': len(new_faces),
        'quads': quad_count,
        'split_edges': len(selected),
        'max_rest_delta': max((x[4] for x in selected.values()), default=0.0),
        'rest_diagonal': diagonal,
        'locks': dict(locks),
    }


@dataclass(frozen=True)
class _RestPose:
    """One mesh's original bone-space and rest-space geometry."""

    forward: dict[int, Matrix]
    inverse: dict[int, Matrix]
    vertices: list[Vector]
    normals: list[Vector]
    local_bounds: dict
    diagonal: float


_Edge = tuple[int, int]
_Incident = tuple[int, int, int]
_Candidate = tuple[float, int, int, list[_Incident]]
_Split = tuple[tuple[float, ...], Vector, Vector, tuple[float, ...], float]


def _find_eligible_edges(
    mesh: bmd.Mesh,
    faces: list[bmd.Face],
    pose: _RestPose,
    face_dirs: list[Vector],
    locks: Counter[str],
) -> list[_Candidate]:
    base = mesh.vertices
    rest = pose.vertices
    normal_world = pose.normals
    uniform = [len({base[i].node for i in f.vertices}) == 1 for f in faces]
    edges = defaultdict(list)
    for fi, face in enumerate(faces):
        for j in range(3):
            k = (j + 1) % 3
            a, b = face.vertices[j], face.vertices[k]
            edges[key(a, b)].append((fi, j, k) if a < b else (fi, k, j))
    candidates = []
    for edge, incidents in edges.items():
        if len(incidents) != 2:
            locks['open_or_nonmanifold'] += 1
            continue
        (fi, a0, b0), (fj, a1, b1) = incidents
        # A repeated same-direction half edge cannot be treated as a smooth surface.
        if (b0 == (a0 + 1) % 3) == (b1 == (a1 + 1) % 3):
            locks['winding'] += 1
            continue
        a, b = edge
        f, g = faces[fi], faces[fj]
        node = base[a].node
        if not uniform[fi] or not uniform[fj] or base[b].node != node:
            locks['rigid_joint'] += 1
            continue
        if any(mesh.uvs[f.uvs[u]] != mesh.uvs[g.uvs[v]] for u, v in ((a0, a1), (b0, b1))):
            locks['uv_seam'] += 1
            continue
        if face_dirs[fi].dot(face_dirs[fj]) < CREASE_COS:
            locks['crease'] += 1
            continue
        if any(mesh.normals[n].node != node for n in (f.normals[a0], g.normals[a1], f.normals[b0], g.normals[b1])):
            locks['legacy_normal_node'] += 1
            continue
        if any(
            normal_world[f.normals[u]].length_squared < MIN_NORMAL
            or normal_world[f.normals[u]].dot(normal_world[g.normals[v]]) < AUTHORED_NORMAL_COS
            for u, v in ((a0, a1), (b0, b1))
        ):
            locks['authored_crease'] += 1
            continue
        candidates.append((-(rest[b] - rest[a]).length_squared, a, b, incidents))
    return candidates


def _choose_budgeted_splits(
    mesh: bmd.Mesh,
    faces: list[bmd.Face],
    remaining: int,
    pose: _RestPose,
    candidates: list[_Candidate],
    locks: Counter[str],
) -> dict[_Edge, _Split]:
    base = mesh.vertices
    rest = pose.vertices
    normal_world = pose.normals
    forward, inverse = pose.forward, pose.inverse
    original_bounds, diagonal = pose.local_bounds, pose.diagonal
    candidates.sort()
    capacity = max(
        0,
        min(
            MAX_VERTICES - len(base),
            MAX_NORMALS - len(mesh.normals),
            MAX_UVS - len(mesh.uvs),
            (MAX_TRIANGLES - len(faces)) // 2,
            remaining // 2,
        ),
    )
    # Both incident faces gain exactly one triangle per picked edge.
    selected = {}
    for _, a, b, ((fi, a0, b0), (fj, a1, b1)) in candidates[:capacity]:
        f, g = faces[fi], faces[fj]
        node = base[a].node
        na = (normal_world[f.normals[a0]] + normal_world[g.normals[a1]]).normalized()
        nb = (normal_world[f.normals[b0]] + normal_world[g.normals[b1]]).normalized()
        pos, world, direction, error = _choose_midpoint(
            rest, (na, nb), base, (0, 1), a, b, forward[node], inverse[node], original_bounds[node], diagonal
        )
        uv_a, uv_b = mesh.uvs[f.uvs[a0]], mesh.uvs[f.uvs[b0]]
        uv = f32_tuple(tuple((x + y) * 0.5 for x, y in zip(uv_a, uv_b)))
        selected[(a, b)] = (pos, world, direction, uv, error)
    locks['budget'] = max(0, len(candidates) - capacity)

    return selected


def _discard_folded_splits(
    faces: list[bmd.Face],
    face_dirs: list[Vector],
    area_vectors: list[Vector],
    rest: list[Vector],
    selected: dict[_Edge, _Split],
    locks: Counter[str],
) -> None:
    # Feathering must not turn a thin or obtuse source triangle inside out.
    # Remove all selected incident edges if ANY child fails and retry; edges
    # are removed globally, so there can be no T-junctions after this pass.
    while selected:
        rejected = set()
        for face, parent_dir, parent_area in zip(faces, face_dirs, area_vectors):
            v = face.vertices
            ek = [key(v[j], v[(j + 1) % 3]) for j in range(3)]
            mask = [edge in selected for edge in ek]
            if not any(mask):
                continue
            points = [rest[i] for i in v] + [selected[e][1] if e in selected else None for e in ek]
            if _children_reverse_orientation(mask, points, parent_dir, parent_area):
                rejected.update(edge for edge in ek if edge in selected)
        if not rejected:
            break
        for edge in rejected:
            del selected[edge]
        locks['envelope_reject'] += len(rejected)


def _children_reverse_orientation(
    mask: list[bool],
    points: list[Vector | None],
    parent_dir: Vector,
    parent_area: Vector,
) -> bool:
    minimum_child_area = parent_area.length * MIN_CHILD_ORIENTATION_RATIO
    for part in templates(mask):
        cross = triangle_area_vector([points[index] for index in part])
        if not math.isfinite(cross.length_squared) or cross.dot(parent_dir) < minimum_child_area:
            return True
    return False


def _emit_split_geometry(
    mesh: bmd.Mesh,
    faces: list[bmd.Face],
    pose: _RestPose,
    selected: dict[_Edge, _Split],
) -> tuple[list[bmd.Vertex], list[bmd.Normal], list[tuple[float, float]], list[bmd.Face]]:
    base = mesh.vertices
    rest = pose.vertices
    inverse = pose.inverse
    new_vertices, new_normals, new_uvs = map(list, (base, mesh.normals, mesh.uvs))
    edge_indices = {}
    geometric_normals = {e: Vector((0.0, 0.0, 0.0)) for e in selected}
    for face in faces:
        v = face.vertices
        ek = [key(v[j], v[(j + 1) % 3]) for j in range(3)]
        mask = [e in selected for e in ek]
        if not any(mask):
            continue
        points = [rest[i] for i in v] + [selected[e][1] if e in selected else None for e in ek]
        for part in templates(mask):
            cross = triangle_area_vector([points[i] for i in part])
            midpoint_corners = [index for index in part if index >= 3]
            for index in midpoint_corners:
                geometric_normals[ek[index - 3]] += cross
    for e, (pos, world, authored, uv, error) in selected.items():
        node = base[e[0]].node
        idx = len(new_vertices)
        edge_indices[e] = (idx, len(new_normals), len(new_uvs))
        new_vertices.append(bmd.Vertex(node, pos))
        smooth = geometric_normals[e].normalized()
        # Preserve deliberately bent/chrome authored shading. Only blend in
        # measured curvature when it agrees with the authored normal field.
        direction = (
            (smooth + authored * 3).normalized() if smooth.dot(authored) >= AUTHORED_NORMAL_COS else authored
        )
        local = (inverse[node].to_3x3() @ direction).normalized()
        normal = f32_tuple(local)
        if not all(math.isfinite(c) for c in normal) or abs(math.sqrt(sum(c * c for c in normal)) - 1) > 1e-5:
            raise ValueError('non-unit reconstructed BMD normal')
        new_normals.append(bmd.Normal(node, normal, idx))
        new_uvs.append(uv)
    new_faces = []
    for f in faces:
        e = [edge_indices.get(key(f.vertices[j], f.vertices[(j + 1) % 3])) for j in range(3)]
        if not any(e):
            new_faces.append(f)
            continue
        corner = list(zip(f.vertices, f.normals, f.uvs)) + e
        new_faces.extend(
            bmd.Face(*tuple(tuple(corner[i][j] for i in part) for j in range(3)))
            for part in templates([x is not None for x in e])
        )
    return new_vertices, new_normals, new_uvs, new_faces


def _pose_check(anim, model, deformation_bound):
    """Prove the bound for every key by checking rigid orthonormal palettes.

    Every added vertex is a bounded offset from the midpoint of an old edge
    wholly inside one rigid segment; moving endpoints use exactly this same
    matrix at every time/key. No expensive re-evaluation of every vertex at
    every frame is needed to bound this error.
    """
    # The parsed skeleton tail encodes every bone/action input. Cache only
    # actual parsed assets (mathematical unit inputs may have empty raw tails).
    digest = hashlib.sha256(anim.skeleton_bytes).digest() if len(anim.skeleton_bytes) else None
    if digest is not None and digest in _PALETTE_CACHE:
        checked, norm_limit = _PALETTE_CACHE[digest]
        return checked, deformation_bound * norm_limit
    # Verify the full active palette so an armor set can reuse the result.
    nodes = tuple(i for i, bone in enumerate(anim.bones) if not bone.dummy)
    checked = 0
    norm_limit = 1.0
    for ai, action in enumerate(anim.actions):
        for frame in range(action.key_count):
            palette = bmd.pose(model, ai, frame, skeleton=anim if anim is not model else None)
            for node in nodes:
                norm_limit = max(norm_limit, _rotation_norm_bound(palette[node]))
            checked += 1
    if digest is not None:
        if len(_PALETTE_CACHE) >= 128:
            del _PALETTE_CACHE[next(iter(_PALETTE_CACHE))]
        _PALETTE_CACHE[digest] = (checked, norm_limit)
    return checked, deformation_bound * norm_limit


def _rotation_norm_bound(matrix: bmd.Matrix) -> float:
    if not all(math.isfinite(value) for row in matrix for value in row):
        raise ValueError('non-finite animation transform')
    for row in range(3):
        for column in range(3):
            dot = sum(matrix[row][axis] * matrix[column][axis] for axis in range(3))
            diagonal = 1 if row == column else 0
            if abs(dot - diagonal) > 1e-4:
                raise ValueError('nonrigid animation transform')

    # Gershgorin bound on the squared spectral norm includes rounding error.
    return math.sqrt(
        max(
            sum(abs(sum(matrix[row][axis] * matrix[column][axis] for axis in range(3))) for column in range(3))
            for row in range(3)
        )
    )


def remaster_model(
    model: bmd.Model,
    skeleton: bmd.Model | None = None,
    *,
    preserve_meshes: Collection[int] = (),
    require_skeleton: bool = False,
    max_triangle_growth_factor: float | None = None,
) -> tuple[bmd.Model, dict[str, object]]:
    nodes = {v.node for mesh in model.meshes for v in (*mesh.vertices, *mesh.normals)}
    external = any(b >= len(model.bones) for b in nodes)
    if (external or require_skeleton) and skeleton is None:
        raise ValueError('model requires an external skeleton; specify the original Player.bmd')
    external = external or require_skeleton
    anim = skeleton if external else model
    if any(b < 0 or b >= len(anim.bones) for b in nodes):
        raise ValueError('asset uses nodes absent from supplied skeleton')
    if any(anim.bones[b].dummy for b in nodes):
        raise ValueError('asset uses a dummy bone, which the engine does not transform')
    rest = bmd.pose(model, skeleton=skeleton if external else None)
    face_count = sum(sum(len(f.vertices) - 2 for f in m.faces) for m in model.meshes)
    old_polygons = sum(len(m.faces) for m in model.meshes)
    if face_count > MAX_TRIANGLES and old_polygons != face_count:
        raise ValueError('quad conversion exceeds global fallback shadow budget')
    remaining = max(0, MAX_TRIANGLES - face_count)
    # Apply a caller's size budget before edge selection; rejecting a gap-free
    # split after building it would unnecessarily discard safe geometry.
    if max_triangle_growth_factor is not None:
        if not 1 <= max_triangle_growth_factor <= MAX_TRIANGLE_GROWTH_FACTOR:
            raise ValueError('max_triangle_growth_factor must be between 1 and 4')
        remaining = min(remaining, int(face_count * (max_triangle_growth_factor - 1)))
    meshes, reports = [], []
    for index, m in enumerate(model.meshes):
        locked = index in preserve_meshes
        if locked and any(len(face.vertices) != 3 for face in m.faces):
            raise ValueError('procedural mesh has non-triangle polygons; cannot change its topology safely')
        candidate, report = refine_mesh(m, rest, 0 if locked else remaining)
        if locked:
            report['procedural_mesh_locked'] = True
        remaining -= report['split_edges'] * 2
        meshes.append(candidate)
        reports.append(report)
    delta = max((r['max_rest_delta'] for r in reports), default=0.0)
    checked, posed_bound = _pose_check(anim, model, delta)
    return replace(model, meshes=meshes), {
        'meshes': reports,
        'triangles_after': sum(len(m.faces) for m in meshes),
        'triangle_equivalents_before': face_count,
        'animation_keys_verified': checked,
        'max_world_delta_bound': posed_bound,
        'external_skeleton': external,
        'preexisting_shadow_budget_overage': face_count > MAX_TRIANGLES,
    }


def remaster_file(
    src: str | Path,
    dst: str | Path,
    *,
    skeleton: bmd.Model | str | Path | None = None,
    max_triangle_growth_factor: float | None = None,
) -> dict[str, object]:
    src, dst = Path(src), Path(dst)
    if src.resolve() == dst.resolve() or dst.exists():
        raise ValueError(f'original or existing file will not be overwritten: {dst}')
    model = bmd.load(src)
    skeleton_data = bmd.load(Path(skeleton)) if isinstance(skeleton, (str, Path)) else skeleton
    stem = src.stem.casefold()
    suffix = stem.removeprefix('monster')
    parent = src.parent.name.casefold()
    preserve = ()
    if parent == 'monster' and suffix.isascii() and suffix.isdecimal() and len(suffix) <= MAX_MONSTER_ID_DIGITS:
        num = int(suffix)
        preserve = BUILTIN_WAVE_MESHES.get(num, set()) | BUILTIN_CLOTH_MESHES.get(num, set())
    elif parent == 'player':
        preserve = PLAYER_CLOTH_MESHES.get(stem, ())
    result, report = remaster_model(
        model,
        skeleton_data,
        preserve_meshes=preserve,
        require_skeleton=(parent == 'player' and bool(PLAYER_PART.fullmatch(stem))),
        max_triangle_growth_factor=max_triangle_growth_factor,
    )

    output = bmd.encode(result)
    reread = bmd.decode(output)
    _verify_rebuilt_model(model, reread)
    validation_skeleton = skeleton_data if report['external_skeleton'] else None
    bmd.validate_output(reread, skeleton=validation_skeleton)
    with dst.open('xb') as out:
        out.write(output)
    return report


def _verify_rebuilt_model(original: bmd.Model, decoded_output: bmd.Model) -> None:
    if _model_identity(decoded_output) != _model_identity(original):
        raise ValueError('BMD metadata or exact skeleton/animation payload changed')
    for before, after in zip(original.meshes, decoded_output.meshes):
        if before.texture != after.texture or before.texture_name != after.texture_name:
            raise ValueError('BMD mesh slot or texture binding changed')
        if (
            before.vertices != after.vertices[: len(before.vertices)]
            or before.uvs != after.uvs[: len(before.uvs)]
            or before.normals != after.normals[: len(before.normals)]
        ):
            raise ValueError('original vertex coordinates, normals, or UVs changed')
        for face in after.faces:
            if len(face.vertices) != 3:
                raise ValueError('quad leaked into triangle-only output')
            _verify_new_normals(face, after, len(before.normals))


def _verify_new_normals(face: bmd.Face, output: bmd.Mesh, original_normal_count: int) -> None:
    for vertex_index, normal_index in zip(face.vertices, face.normals):
        if normal_index < original_normal_count:
            continue
        normal = output.normals[normal_index]
        vertex = output.vertices[vertex_index]
        if normal.node != vertex.node or normal.bind_vertex != vertex_index:
            raise ValueError('added normal is not bound to its consuming corner')


def _model_identity(model: bmd.Model) -> tuple[bytes, int, bytes, bytes, int, int, int]:
    return (
        model.skeleton_bytes,
        model.version,
        model.name,
        model.file_trailer,
        len(model.meshes),
        len(model.actions),
        len(model.bones),
    )


def main(argv: Sequence[str]) -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--skeleton', type=Path)
    args = parser.parse_args(argv)
    import bpy

    if bpy.app.version != (4, 3, 2):
        raise RuntimeError(f'reproducibility requires Blender 4.3.2, found {bpy.app.version_string}')
    print(
        'HD_GEOMETRY '
        + json.dumps(
            remaster_file(args.input, args.output, skeleton=args.skeleton), sort_keys=True, allow_nan=False
        ),
        flush=True,
    )


if __name__ == '__main__':
    main(sys.argv[sys.argv.index('--') + 1 :] if '--' in sys.argv else sys.argv[1:])
