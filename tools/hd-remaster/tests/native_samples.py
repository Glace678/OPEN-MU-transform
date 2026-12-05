#!/usr/bin/env python3
"""Generated TEST FIXTURE A/B for stock and native MuHDRemaster acceptance.

No game models, textures, or licensed asset dependencies. Geometry and pattern
measurements are intentionally repeatable and survive simple headless builds.
"""

from __future__ import annotations
from collections.abc import Iterable, Sequence
import argparse
import hashlib
import io
import json
import math
import platform
from dataclasses import replace
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
from typing import NamedTuple

import numpy as np
from PIL import Image, ImageDraw, __version__ as pillow_version

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))
import bmd
import real_contract
import textures

RINGS = 48
HEIGHT_SAMPLES = 7
DOME_CENTER = (0.0, 0.0, 2.76)
DOME_RADIUS = 1.18
A_PARTS = ("GloveClass01", "ArmorClass01", "HelmClass01")
A_ROSTER = {
    "id": "sample-a-modular-rigid",
    "kind": "player",
    "skeleton": "Player/Player.bmd",
    "parts": dict(zip(("glove", "armor", "helm"), (f"Player/{name}.bmd" for name in A_PARTS))),
    "rest": [0, 0],
    "motion": [0, 2],
}
B_ROSTER = {
    "id": "sample-b-wing-and-eye",
    "kind": "monster",
    "model": "Monster/FixtureBoss.bmd",
    "additive_meshes": {"model": [1]},
    "rest": [0, 0],
    "motion": [0, 2],
}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def field(s: str) -> bytes:
    raw = s.encode("ascii")
    require(len(raw) <= 32, s)
    return raw.ljust(32, b"\0")


def skeleton() -> bmd.Model:
    tail = struct.pack("<hB", 4, 0)
    tracks = (
        ("root", -1, (0, 0, 0), ((0.0, 0.0, 0.0),) * 4),
        ("bend", 0, (0, 0, -1), ((0, 0, 0), (0.20, 0, 0.07), (0.51, 0, -0.08), (-0.30, 0, 0))),
        ("twist", 1, (0, 0, 2), ((0, 0, 0), (0, -0.20, 0), (0, 0.31, 0), (0, -0.38, 0.10))),
    )
    for name, parent, pivot, rotations in tracks:
        tail += struct.pack("<B32sh24f", 0, field(name), parent, *(pivot * 4), *sum(rotations, ()))
    return bmd.decode(b"BMD\x0a" + bmd.MODEL_HEAD.pack(field("TEST FIXTURE"), 0, len(tracks), 1) + tail)


def node_at(height: float) -> int:
    if height < -1 - 1e-8:
        return 0
    if height < 1 - 1e-8:
        return 1
    return 2


def tube(
    z_low: float,
    z_hi: float,
    palette: Sequence[bmd.Matrix],
    texture: str,
    *,
    radius: float = 1.0,
    y: float = 0,
    x: float = 0,
    slot: int = 0,
    count: int = HEIGHT_SAMPLES,
    node: int | None = None,
    caps: tuple[bool, bool] = (True, True),
) -> bmd.Mesh:
    """Circular casing, with optional true open seams and exact 90° capped edges."""
    verts, norms, uvs, faces = [], [], [], []

    def add(p, norm, uv, owner):
        ix = len(verts)
        verts.append(bmd.Vertex(owner, bmd.inverse_point(palette[owner], p)))
        norms.append(bmd.Normal(owner, bmd.inverse_normal(palette[owner], norm), ix))
        uvs.append(uv)

    rings = [
        [(math.cos(2 * math.pi * i / RINGS), math.sin(2 * math.pi * i / RINGS)) for i in range(RINGS)]
        for _ in range(count)
    ]
    for j, ring in enumerate(rings):
        z = z_low + (z_hi - z_low) * j / (count - 1)
        owner = node_at(z) if node is None else node
        for u, v in ring:
            add((x + radius * u, y + radius * v, z), (u, v, 0), (0.5 + 0.47 * u, 0.5 + 0.47 * v), owner)

    def tri(*indices, normal_indices=None):
        faces.append(bmd.Face(indices, normal_indices or indices, indices))

    for j in range(count - 1):
        for i in range(RINGS):
            a, b = j * RINGS + i, j * RINGS + (i + 1) % RINGS
            c, d = a + RINGS, b + RINGS
            tri(a, b, d)
            tri(a, d, c)
    for upper, closed in zip((False, True), caps):
        if not closed:
            continue
        start = (count - 1) * RINGS if upper else 0
        z = z_hi if upper else z_low
        owner = node_at(z) if node is None else node
        direction = (0, 0, 1 if upper else -1)
        hub = len(verts)
        hub_normal = len(norms)
        add((x, y, z), direction, (0.5, 0.5), owner)
        cap_norms = []
        for i in range(RINGS):
            vi = start + i
            cap_norms.append(len(norms))
            norms.append(bmd.Normal(owner, bmd.inverse_normal(palette[owner], direction), vi))
        for i in range(RINGS):
            r, s = (i, (i + 1) % RINGS) if upper else ((i + 1) % RINGS, i)
            tri(hub, start + r, start + s, normal_indices=(hub_normal, cap_norms[r], cap_norms[s]))
    return bmd.Mesh(verts, norms, uvs, faces, slot, field(texture))


def helmet_dome(palette: Sequence[bmd.Matrix]) -> bmd.Mesh:
    """A real capped hemisphere with analytic radial shading normals."""
    vertices, normals, uvs, faces = [], [], [], []
    node = 2
    longitude, bands = 32, 10

    def point(direction, uv, cap=False):
        i = len(vertices)
        xyz = tuple(DOME_CENTER[j] + DOME_RADIUS * direction[j] for j in range(3))
        vertices.append(bmd.Vertex(node, bmd.inverse_point(palette[node], xyz)))
        normals.append(bmd.Normal(node, bmd.inverse_normal(palette[node], (0, 0, -1) if cap else direction), i))
        uvs.append(uv)
        return i

    for band in range(bands):
        phi = math.pi * band / (2 * bands)
        for step in range(longitude):
            theta = 2 * math.pi * step / longitude
            u, v = math.cos(phi) * math.cos(theta), math.cos(phi) * math.sin(theta)
            point((u, v, math.sin(phi)), (0.5 + 0.45 * u, 0.5 + 0.45 * v))
    peak = point((0, 0, 1), (0.5, 0.5))
    base = point((0, 0, 0), (0.5, 0.5), cap=True)
    down = bmd.inverse_normal(palette[node], (0, 0, -1))
    flat = len(normals)
    normals.extend(bmd.Normal(node, down, i) for i in range(longitude))

    def face(index, normal_indices=None):
        faces.append(bmd.Face(index, normal_indices or index, index))

    for band in range(bands):
        for j in range(longitude):
            k = (j + 1) % longitude
            a, b = longitude * band + j, longitude * band + k
            if band == bands - 1:
                face((a, b, peak))
            else:
                face((a, b, b + longitude))
                face((a, b + longitude, a + longitude))
            if band == 0:
                face((base, k, j), (base, flat + k, flat + j))
    return bmd.Mesh(vertices, normals, uvs, faces, 1, field("fixture-dome.jpg"))


def shoulder_plates(palette: Sequence[bmd.Matrix]) -> bmd.Mesh:
    """Two closed steel plates. All measured box edges are exact 90°."""
    vertices, normals, uvs, faces = [], [], [], []
    node = 1
    sides = (
        ((0, 3, 2, 1), (0, 0, -1)),
        ((4, 5, 6, 7), (0, 0, 1)),
        ((0, 1, 5, 4), (0, -1, 0)),
        ((1, 2, 6, 5), (1, 0, 0)),
        ((2, 3, 7, 6), (0, 1, 0)),
        ((3, 0, 4, 7), (-1, 0, 0)),
    )
    for side in (-1, 1):
        start = len(vertices)
        x0, x1 = sorted((side * 0.60, side * 1.82))
        y0, y1, z0, z1 = -0.52, 0.48, 0.50, 0.86
        corners = (
            (x0, y0, z0),
            (x1, y0, z0),
            (x1, y1, z0),
            (x0, y1, z0),
            (x0, y0, z1),
            (x1, y0, z1),
            (x1, y1, z1),
            (x0, y1, z1),
        )
        vertices.extend(bmd.Vertex(node, bmd.inverse_point(palette[node], p)) for p in corners)
        for quad, n in sides:
            normal_start, uv_start = len(normals), len(uvs)
            normals.extend(bmd.Normal(node, bmd.inverse_normal(palette[node], n), start + i) for i in quad)
            uvs.extend(((0, 0), (1, 0), (1, 1), (0, 1)))
            for tri in ((0, 1, 2), (0, 2, 3)):
                faces.append(
                    bmd.Face(
                        tuple(start + quad[i] for i in tri),
                        tuple(normal_start + i for i in tri),
                        tuple(uv_start + i for i in tri),
                    )
                )
    return bmd.Mesh(vertices, normals, uvs, faces, 1, field("fixture-shoulder.jpg"))


def wing(palette: Sequence[bmd.Matrix]) -> bmd.Mesh:
    """A detached bilateral test membrane with two cross-bone hinge bands."""
    vertices, normals, uvs, faces = [], [], [], []
    for side in (-1, 1):
        base = len(vertices)
        for i in range(9):
            for j in range(5):
                u, v = i / 8, j / 4
                p = (side * (0.85 + 2.4 * u), 0.36 + 0.24 * u + 0.29 * u * v, -0.50 + 2.10 * v + 1.03 * u * (1 - v))
                node = 1 if i < 5 else 2
                vi = len(vertices)
                vertices.append(bmd.Vertex(node, bmd.inverse_point(palette[node], p)))
                normal = (side * 0.16, -0.96, 0.18)
                normals.append(bmd.Normal(node, bmd.inverse_normal(palette[node], normal), vi))
                uvs.append((u, 1 - v))
        for i in range(8):
            for j in range(4):
                a, b = base + 5 * i + j, base + 5 * i + j + 1
                triangles = ((a, a + 5, b + 5), (a, b + 5, b))
                faces.extend(_wing_faces(triangles, side))
    return bmd.Mesh(vertices, normals, uvs, faces, 2, field("fixture-wing.tga"))


def _wing_faces(triangles: Sequence[tuple[int, int, int]], side: int) -> list[bmd.Face]:
    winding = triangles if side > 0 else [triangle[::-1] for triangle in triangles]
    return [bmd.Face(triangle, triangle, triangle) for triangle in winding]


def write_assets(root: Path) -> None:
    for category in ("Player", "Monster", "NPC"):
        (root / category).mkdir(parents=True)
    rig = skeleton()
    palette = bmd.pose(rig)
    (root / "Player/Player.bmd").write_bytes(bmd.encode(rig))
    for n, name in enumerate(A_PARTS):
        part = tube(-3 + n * 2, -1 + n * 2, palette, "fixture-shell.jpg", caps=(n == 0, n == len(A_PARTS) - 1))
        ornaments = []
        if n == 1:
            ornaments.append(shoulder_plates(palette))
        elif n == 2:
            ornaments.append(helmet_dome(palette))
        model = replace(
            rig,
            name=field("TEST FIXTURE A"),
            meshes=[part, *ornaments],
            actions=(),
            bones=(),
            skeleton_bytes=memoryview(b""),
            version=(0x0C if n % 2 else 0x0A),
        )
        (root / "Player" / f"{name}.bmd").write_bytes(bmd.encode(model))
    torso = tube(-2, 2.4, palette, "fixture-body.jpg", count=18)
    eyes = tube(0.42, 0.96, palette, "fixture-eyes.jpg", radius=0.55, y=-1.0, slot=1, count=3, node=1)
    boss = replace(rig, name=field("TEST FIXTURE B"), meshes=[torso, eyes, wing(palette)], version=0x0C)
    (root / "Monster/FixtureBoss.bmd").write_bytes(bmd.encode(boss))
    # Legitimate V10 encoder path marked, and a category sentinel for native scans.
    tiny = tube(-1, 0, palette, "fixture-npc.jpg", count=3)
    (root / "NPC/FixtureLoaderSentinel.bmd").write_bytes(bmd.encode(replace(rig, meshes=[tiny])))
    img = Image.new("RGB", (128, 128))
    img.putdata(
        [(37 + (x // 16) * 11, 55 + (y // 16) * 14, 130 + (x + y) // 7) for y in range(128) for x in range(128)]
    )

    def jpg(path, picture):
        stream = io.BytesIO()
        picture.save(stream, format="JPEG", quality=100, subsampling=0)
        path.write_bytes(bytes(24) + stream.getvalue())

    jpg(root / "Player/fixture-shell.OZJ", img)
    jpg(root / "Player/fixture-dome.OZJ", Image.new("RGB", (128, 128), (59, 171, 180)))
    jpg(root / "Player/fixture-shoulder.OZJ", Image.new("RGB", (128, 128), (213, 138, 53)))
    jpg(root / "Monster/fixture-body.OZJ", img)
    jpg(root / "NPC/fixture-npc.OZJ", img)
    eyes_image = Image.new("RGB", (128, 128))
    ed = ImageDraw.Draw(eyes_image)
    for left, right in ((32, 52), (76, 96)):
        ed.ellipse((left, 56, right, 71), fill=(245, 158, 43))
        ed.ellipse((left + 5, 59, right - 5, 68), fill=(255, 234, 167))
    jpg(root / "Monster/fixture-eyes.OZJ", eyes_image)
    img = Image.new("RGBA", (128, 128), (255, 230, 255, 0))
    drawer = ImageDraw.Draw(img)
    drawer.polygon(((4, 29), (107, 14), (127, 101), (95, 109), (5, 100)), fill=(16, 160, 232, 172))
    drawer.ellipse((36, 33, 65, 63), fill=(250, 250, 250, 0))
    drawer.ellipse((79, 45, 107, 78), fill=(250, 250, 250, 0))
    header = bytes(4) + struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, 128, 128, 32, 8)
    (root / "Monster/fixture-wing.OZT").write_bytes(header + img.tobytes("raw", "BGRA", 0, -1))


def digest_tree(root: Path) -> dict[str, str]:
    return {
        p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
        for p in sorted(root.rglob("*"))
        if p.is_file()
    }


def volume(mesh: bmd.Mesh, points: Sequence[bmd.Vec3]) -> float:
    return abs(
        sum(
            real_contract.dot(points[a], real_contract.cross(points[b], points[c]))
            for a, b, c in (face.vertices for face in mesh.faces)
        )
        / 6
    )


def angular_degrees(a: bmd.Vec3, b: bmd.Vec3) -> float:
    return math.degrees(
        math.acos(max(-1.0, min(1.0, real_contract.dot(real_contract.unit(a), real_contract.unit(b)))))
    )


def face_edges(mesh: bmd.Mesh) -> dict:
    edges = {}
    for i, face in enumerate(mesh.faces):
        for j, a in enumerate(face.vertices):
            b = face.vertices[(j + 1) % 3]
            edge = (min(a, b), max(a, b))
            edges.setdefault(edge, []).append(i)
    return edges


def cap_angles(mesh: bmd.Mesh, palette: Sequence[bmd.Matrix], rim_edges: Iterable[tuple[int, int]]) -> list[float]:
    """Authored corner normal separation across both sides of unchanged 90° rims."""
    edges = face_edges(mesh)
    angles = []
    for edge in rim_edges:
        neighbors = edges[edge]
        require(len(neighbors) == 2, "Fixture cap edge lost manifold adjacency")
        for vertex in edge:
            normals = []
            for neighbor in neighbors:
                f = mesh.faces[neighbor]
                n = mesh.normals[f.normals[f.vertices.index(vertex)]]
                normals.append(bmd.transform_normal(palette[n.node], n.normal))
            angles.append(angular_degrees(*normals))
    return angles


def soft_strip_metrics(mesh: bmd.Mesh, palette: Sequence[bmd.Matrix], low: float, high: float) -> dict:
    """Geometric normal jump across neighboring tessellated faces, not authored shading alone."""
    pos = [bmd.transform_point(palette[v.node], v.position) for v in mesh.vertices]
    faces = {
        i: f for i, f in enumerate(mesh.faces) if all(low - 1e-5 <= pos[vi][2] <= high + 1e-5 for vi in f.vertices)
    }
    require(faces, "Empty soft strip")
    geom = {}
    ideal_error = []
    for i, f in faces.items():
        a, b, c = [pos[v] for v in f.vertices]
        n = real_contract.cross(real_contract.vec_sub(b, a), real_contract.vec_sub(c, a))
        radial = ((a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, 0)
        geom[i] = n
        ideal_error.append(angular_degrees(n, radial))
    jumps, corner_steps = [], []
    for edge, adj in face_edges(mesh).items():
        if len(adj) != 2 or not all(i in faces for i in adj):
            continue
        jumps.append(angular_degrees(geom[adj[0]], geom[adj[1]]))
        # Neighboring positions along a shared edge should advance through the
        # same shading direction with smaller angular steps after refinement.
        for face in (faces[i] for i in adj):
            normals = [mesh.normals[face.normals[face.vertices.index(vertex)]] for vertex in edge]
            corner_steps.append(
                angular_degrees(*(bmd.transform_normal(palette[n.node], n.normal) for n in normals))
            )
    require(jumps and corner_steps, "Soft strip has no face adjacencies")
    return {
        "triangles": len(faces),
        "shared_edges": len(jumps),
        "adjacent_face_normal_jump_p95_deg": float(np.percentile(jumps, 95)),
        "adjacent_face_normal_jump_max_deg": max(jumps),
        "adjacent_vertex_shading_normal_step_p95_deg": float(np.percentile(corner_steps, 95)),
        "adjacent_vertex_shading_normal_step_max_deg": max(corner_steps),
        "geometric_vs_analytic_radial_error_mean_deg": float(np.mean(ideal_error)),
    }


def dome_metrics(mesh: bmd.Mesh, palette: Sequence[bmd.Matrix]) -> dict:
    """Measure sampled spherical geometry; exclude the flat base and rim."""
    pos = [bmd.transform_point(palette[v.node], v.position) for v in mesh.vertices]
    faces = {i: f for i, f in enumerate(mesh.faces) if min(pos[v][2] for v in f.vertices) > DOME_CENTER[2] + 0.10}
    geom, normal_error = {}, []
    for i, f in faces.items():
        a, b, c = [pos[v] for v in f.vertices]
        n = real_contract.cross(real_contract.vec_sub(b, a), real_contract.vec_sub(c, a))
        mid = tuple((a[j] + b[j] + c[j]) / 3 for j in range(3))
        geom[i] = n
        normal_error.append(angular_degrees(n, real_contract.vec_sub(mid, DOME_CENTER)))
    jump = [
        angular_degrees(geom[adj[0]], geom[adj[1]])
        for adj in face_edges(mesh).values()
        if len(adj) == 2 and all(i in geom for i in adj)
    ]
    radial_error = [abs(math.dist(p, DOME_CENTER) - DOME_RADIUS) for p in pos if p[2] > DOME_CENTER[2] + 0.10]
    require(jump and radial_error, "Missing helm dome angular or radial coverage")
    return {
        "total_triangles": len(mesh.faces),
        "spherical_faces_sampled": len(faces),
        "adjacent_normal_jump_p95_deg": float(np.percentile(jump, 95)),
        "normal_vs_analytic_sphere_mean_deg": float(np.mean(normal_error)),
        "max_radial_deviation": max(radial_error),
    }


def helm_and_shoulder_metrics(
    before: bmd.Model, after: bmd.Model, palette0: Sequence[bmd.Matrix], palette1: Sequence[bmd.Matrix]
) -> dict:
    dome0 = dome_metrics(before[2].meshes[1], palette0)
    dome1 = dome_metrics(after[2].meshes[1], palette1)
    require(
        dome1["total_triangles"] >= 4 * dome0["total_triangles"]
        and dome1["adjacent_normal_jump_p95_deg"] < dome0["adjacent_normal_jump_p95_deg"]
        and dome1["normal_vs_analytic_sphere_mean_deg"] < dome0["normal_vs_analytic_sphere_mean_deg"]
        and dome1["max_radial_deviation"] < 0.01,
        f"Hemisphere was not faithfully smoothed: {dome0} -> {dome1}",
    )
    shoulder0, shoulder1 = before[1].meshes[1], after[1].meshes[1]
    candidate = sorted(face_edges(shoulder0))
    rim = [edge for edge in candidate if min(cap_angles(shoulder0, palette0, [edge])) > 89.99]
    require(len(rim) == 24, "Expected two plate boxes with 12 orthogonal edges each")
    old_angles, new_angles = (cap_angles(m, p, rim) for m, p in ((shoulder0, palette0), (shoulder1, palette1)))
    max_delta = max(abs(a - b) for a, b in zip(old_angles, new_angles))
    require(
        max_delta <= 0.01 and min(new_angles) >= 89.99 and max(new_angles) <= 90.01,
        f"Armor shoulder edges have softened: Δ={max_delta}°",
    )

    def world(mesh, palette):
        return [bmd.transform_point(palette[v.node], v.position) for v in mesh.vertices]

    orig, hd = world(shoulder0, palette0), world(shoulder1, palette1)
    max_off_plane = 0.0
    for p in hd:
        box = orig[:8] if p[0] < 0 else orig[8:]
        limits = [(min(axis), max(axis)) for axis in zip(*box)]
        require(
            all(lo - 1e-5 <= v <= hi + 1e-5 for v, (lo, hi) in zip(p, limits)),
            "A plate point escaped the original armor AABB",
        )
        max_off_plane = max(
            max_off_plane, min(abs(p[i] - plane) for i, planes in enumerate(limits) for plane in planes)
        )
    require(max_off_plane <= 1e-5, f"A plate surface became curved: {max_off_plane}")
    return {
        "helmet_hemisphere": {"before": dome0, "after": dome1},
        "shoulder_plates": {
            "preserved_hard_edges": len(rim),
            "angle_samples": len(new_angles),
            "before_angle_deg": [min(old_angles), max(old_angles)],
            "after_angle_deg": [min(new_angles), max(new_angles)],
            "max_angle_change_deg": max_delta,
            "max_distance_from_plane": max_off_plane,
        },
    }


def canonical_a_paths(root: Path) -> list[Path]:
    return [root / "Player" / f"{name}.bmd" for name in A_PARTS]


def independently_measure(original: Path, target: Path) -> dict:
    result = {}
    rig_in, rig_out = (bmd.load(root / "Player/Player.bmd") for root in (original, target))
    require(rig_in.skeleton_bytes == rig_out.skeleton_bytes, "shared A animation bytes changed")
    a0 = [bmd.load(p) for p in canonical_a_paths(original)]
    a1 = [bmd.load(p) for p in canonical_a_paths(target)]
    boss0, boss1 = (bmd.load(root / B_ROSTER["model"]) for root in (original, target))
    require(len(boss0.meshes) == len(boss1.meshes) == 3, "B mesh slots differ")
    require({m.version for m in (*a0, boss0)} == {0x0A, 0x0C}, "v10/v12 not both exercised")
    edges = _verify_original_edges(a0, a1, boss0, boss1, rig_in, rig_out)
    seam_open_edges = _verify_a_open_seams(a0, a1)
    poses = _verify_pose_geometry(a0, a1, boss0, boss1, rig_in, rig_out)
    seam, volume_delta, largest = poses.seam, poses.volume_delta, poses.largest
    old_cap_angles, new_cap_angles = edges.old_cap_angles, edges.new_cap_angles
    rigid_joint_triangles, locked_cap_edges = edges.rigid_joint_triangles, edges.locked_cap_edges
    require(seam < 1e-5, f"seam separation {seam:.8g}; allowed <1e-5")
    require(volume_delta < 0.02, f"closed volume changed {volume_delta:.3%}; allowed <2%")
    require(largest < 0.16, f"new vertices exceed stock surface-point envelope: {largest:.3%}")
    old, new = boss0.meshes[0], boss1.meshes[0]
    # Select three whole axial strips in the fully eligible rigid tubular
    # interior, away from the shared joints and 90° caps.
    low = -2 + 4.4 * 7 / 17
    high = -2 + 4.4 * 10 / 17
    soft_before = soft_strip_metrics(old, bmd.pose(boss0), low, high)
    soft_after = soft_strip_metrics(new, bmd.pose(boss1), low, high)
    soft_old, soft_new = soft_before["triangles"], soft_after["triangles"]
    require(soft_old == 3 * 2 * RINGS, f"Unexpected source strip triangle count: {soft_old}")
    ratio = soft_new / soft_old
    require(4 <= ratio <= 9, f"Eligible soft torso strip multiplier {ratio:.4f} is outside [4, 9]")
    require(rigid_joint_triangles > 0 and locked_cap_edges > 0, "Missing intended fixture edge coverage")
    max_angle_change = max(abs(a - b) for a, b in zip(old_cap_angles, new_cap_angles))
    require(
        max_angle_change <= 0.01 and min(new_cap_angles) >= 89.99 and max(new_cap_angles) <= 90.01,
        f"Hard lip corner normals moved away from 90 degrees ({max_angle_change:.4f}° delta)",
    )
    require(
        soft_after["adjacent_face_normal_jump_p95_deg"] < soft_before["adjacent_face_normal_jump_p95_deg"]
        and soft_after["adjacent_vertex_shading_normal_step_p95_deg"]
        < soft_before["adjacent_vertex_shading_normal_step_p95_deg"]
        and soft_after["geometric_vs_analytic_radial_error_mean_deg"]
        < soft_before["geometric_vs_analytic_radial_error_mean_deg"],
        f"Smooth-strip normal continuity did not improve: {soft_before} -> {soft_after}",
    )
    result["hard_cap_normal_angle_deg"] = {
        "samples": len(old_cap_angles),
        "before_range": [min(old_cap_angles), max(old_cap_angles)],
        "after_range": [min(new_cap_angles), max(new_cap_angles)],
        "max_delta": max_angle_change,
    }
    result["b_torso_soft_normal_continuity"] = {"before": soft_before, "after": soft_after}
    result["rigid_joint_triangles_unchanged"] = rigid_joint_triangles
    result["hard_cap_edges_undivided"] = locked_cap_edges
    result.update(helm_and_shoulder_metrics(a0, a1, bmd.pose(rig_in), bmd.pose(rig_out)))
    result["a_open_boundary_pre_and_post_edge_checks"] = seam_open_edges
    result["a_two_rings_seam_max"] = seam
    result["closed_volume_fraction_max"] = volume_delta
    result["posed_nearest_vertex_ratio_max"] = largest
    result["b_torso_whole_triangle_multiplier"] = len(new.faces) / len(old.faces)
    result["b_torso_soft_strip"] = {"triangles_before": soft_old, "triangles_after": soft_new, "factor": ratio}
    return result


class _EdgeChecks(NamedTuple):
    rigid_joint_triangles: int
    locked_cap_edges: int
    old_cap_angles: list[float]
    new_cap_angles: list[float]


def _verify_original_edges(
    a0: list[bmd.Model],
    a1: list[bmd.Model],
    boss0: bmd.Model,
    boss1: bmd.Model,
    rig_in: bmd.Model,
    rig_out: bmd.Model,
) -> _EdgeChecks:
    rigid_joint_triangles = 0
    locked_cap_edges = 0
    old_cap_angles, new_cap_angles = [], []
    for a, b in zip((*a0, boss0), (*a1, boss1)):
        require(
            (a.version, bytes(a.skeleton_bytes)) == (b.version, bytes(b.skeleton_bytes)),
            "skeleton/animation bytes changed",
        )
        require(
            [(m.texture, m.texture_name) for m in a.meshes] == [(m.texture, m.texture_name) for m in b.meshes],
            "material or slot bytes changed",
        )
        require(
            all(new.vertices[: len(old.vertices)] == old.vertices for old, new in zip(a.meshes, b.meshes)),
            "a gauge point moved in bone-local coordinates",
        )
        for mi, (old, new) in enumerate(zip(a.meshes, b.meshes)):
            require(new.normals[: len(old.normals)] == old.normals, "authored hard/soft corner normal moved")
            new_faces = {face.vertices for face in new.faces}
            crossing = [
                face.vertices for face in old.faces if len({old.vertices[vi].node for vi in face.vertices}) > 1
            ]
            require(all(face in new_faces for face in crossing), "cross-bone hinge topology was modified")
            rigid_joint_triangles += len(crossing)
            if (a is boss0 and mi == 2) or (a is not boss0 and mi != 0):
                continue  # wing and A specialist parts have separate tests
            edges = face_edges(new)
            rim_edges = []
            if a is boss0:
                rings = (len(old.vertices) - 2) // RINGS
                starts = (0, (rings - 1) * RINGS)
            elif a is a0[0]:
                starts = (0,)
            elif a is a0[2]:
                starts = ((HEIGHT_SAMPLES - 1) * RINGS,)
            else:
                starts = ()
            rim_edges = _ring_edges(starts)
            for edge in rim_edges:
                require(edge in edges, "90-degree shell cap crease was subdivided")
                locked_cap_edges += 1
            palette_0 = bmd.pose(rig_in if a is not boss0 else boss0)
            palette_1 = bmd.pose(rig_out if b is not boss1 else boss1)
            old_cap_angles.extend(cap_angles(old, palette_0, rim_edges))
            new_cap_angles.extend(cap_angles(new, palette_1, rim_edges))
    return _EdgeChecks(rigid_joint_triangles, locked_cap_edges, old_cap_angles, new_cap_angles)


def _ring_edges(starts: tuple[int, ...]) -> list[tuple[int, int]]:
    return [
        tuple(sorted((start + corner, start + (corner + 1) % RINGS))) for start in starts for corner in range(RINGS)
    ]


def _verify_a_open_seams(a0: list[bmd.Model], a1: list[bmd.Model]) -> int:
    seam_open_edges = 0
    for parts in (a0, a1):
        for left, right in zip(parts, parts[1:]):
            for model, start in ((left, (HEIGHT_SAMPLES - 1) * RINGS), (right, 0)):
                edges = face_edges(model.meshes[0])
                seam_open_edges += _verify_ring_boundary(edges, start)
    require(seam_open_edges == 384, f"Expected 384 pre/post boundary incidences, got {seam_open_edges}")
    return seam_open_edges


def _verify_ring_boundary(edges: dict, start: int) -> int:
    ring = _ring_edges((start,))
    for edge in ring:
        require(len(edges.get(edge, ())) == 1, "A seam edge is not a genuinely open one-face boundary")
    return len(ring)


class _PoseChecks(NamedTuple):
    seam: float
    volume_delta: float
    largest: float


def _verify_pose_geometry(
    a0: list[bmd.Model],
    a1: list[bmd.Model],
    boss0: bmd.Model,
    boss1: bmd.Model,
    rig_in: bmd.Model,
    rig_out: bmd.Model,
) -> _PoseChecks:
    seam = 0.0
    volume_delta = 0.0
    largest = 0.0
    for frame in range(4):
        pa = [bmd.pose(rig, 0, frame) for rig in (rig_in, rig_out)]
        pb = [bmd.pose(rig, 0, frame) for rig in (boss0, boss1)]

        def world(mesh, palette):
            return [bmd.transform_point(palette[v.node], v.position) for v in mesh.vertices]

        for left, right in zip(a1, a1[1:]):
            points_l, points_r = world(left.meshes[0], pa[1]), world(right.meshes[0], pa[1])
            for l, r in zip(points_l[(HEIGHT_SAMPLES - 1) * RINGS : HEIGHT_SAMPLES * RINGS], points_r[:RINGS]):
                seam = max(seam, math.dist(l, r))
        for left, right, palettes, closed_meshes in (
            *((a, b, pa, {1}) for a, b in zip(a0, a1)),
            (boss0, boss1, pb, {0, 1}),
        ):
            closed_delta, posed_delta = _measure_posed_meshes(left, right, palettes, closed_meshes)
            volume_delta = max(volume_delta, closed_delta)
            largest = max(largest, posed_delta)
    return _PoseChecks(seam, volume_delta, largest)


def _measure_posed_meshes(
    left: bmd.Model,
    right: bmd.Model,
    palettes: list[list[bmd.Matrix]],
    closed_meshes: set[int],
) -> tuple[float, float]:
    volume_delta, largest = 0.0, 0.0

    def world(mesh: bmd.Mesh, palette: list[bmd.Matrix]) -> list[bmd.Vec3]:
        return [bmd.transform_point(palette[v.node], v.position) for v in mesh.vertices]

    for index, (before, after) in enumerate(zip(left.meshes, right.meshes)):
        p, q = world(before, palettes[0]), world(after, palettes[1])
        if index in closed_meshes:
            require(
                all(len(neighbors) == 2 for neighbors in face_edges(before).values())
                and all(len(neighbors) == 2 for neighbors in face_edges(after).values()),
                "Volume gauge unexpectedly evaluates an open or nonmanifold mesh",
            )
            v0, v1 = volume(before, p), volume(after, q)
            require(v0 > 1e-5, "invalid volume gauge")
            volume_delta = max(volume_delta, abs(v1 / v0 - 1))
        # Bound new vertices' distance to their old model surface samples
        # across all real motion keys, not just neutral/bind pose.
        diagonal = math.sqrt(sum((max(c) - min(c)) ** 2 for c in zip(*p)))
        for v in q[len(p) :]:
            d = min(math.dist(v, u) for u in p) / diagonal
            largest = max(largest, d)
    return volume_delta, largest


def verify_texture(original: Path, target: Path) -> dict:
    results = {}
    for name, components in (("body", 3), ("eyes", 3), ("wing", 4)):
        path = f"Monster/fixture-{name}.{'OZT' if components == 4 else 'OZJ'}"
        src = textures.decode(original / path)
        converted = textures.decode(target / path)
        require(src.size == (128, 128) and converted.size == (512, 512), f"Bad dimensions {path}")
        require(len(converted.getbands()) == components, f"Wrong channel count {path}")
        if name == "eyes":
            # Distance from the light sources and JPEG boundaries deliberately
            # makes these large patches rather than a single chosen black pixel.
            buf = np.asarray(converted)
            black = np.concatenate((buf[:120], buf[-120:]), axis=0)
            maximum = int(black.max())
            exact_fraction = float(np.mean(np.max(black, axis=2) == 0))
            require(maximum == 0 and exact_fraction == 1.0, f"Black glow matte {maximum}/{exact_fraction}")
            results["eye_black"] = {
                "pixels": int(black.shape[0] * black.shape[1]),
                "max_channel": maximum,
                "exact_black_fraction": exact_fraction,
            }
        elif name == "wing":
            rgba = np.asarray(converted)
            alpha = rgba[:, :, 3]
            hole = alpha[45 * 4 : 51 * 4, 45 * 4 : 51 * 4]
            require(not hole.any(), "Transparent wing cutout lost its zero alpha core")
            require(np.count_nonzero((alpha > 0) & (alpha < 172)) >= 200, "No antialiasing across wing edge")
            # Find transparent pixels immediately adjacent to substantial alpha.
            edge = (alpha[1:, :] == 0) & (alpha[:-1, :] >= 16)
            colors = rgba[1:, :, :3][edge]
            require(len(colors) >= 40, f"Unexpectedly few alpha border pixels: {len(colors)}")
            hue_fraction = float(np.mean((colors[:, 0] < 70) & (colors[:, 2] > 165)))
            require(hue_fraction >= 0.9, f"Transparent border failed color bleed: {hue_fraction}")
            results["wing_edge"] = {
                "transparent_bleed_pixels": len(colors),
                "edge_color_fraction": hue_fraction,
                "zero_alpha_hole_pixels": int(hole.size),
            }
        results[name] = {"before": list(src.size), "after": list(converted.size), "channels": components}
    return results


def run_logged(args: Sequence[str | Path], directory: Path, label: str, env: dict[str, str] | None = None) -> Path:
    args = list(map(str, args))
    log = directory / (label + ".log")
    with log.open("w", encoding="utf-8") as output:
        res = subprocess.run(args, cwd=directory, stdout=output, stderr=subprocess.STDOUT, env=env, timeout=240)
    if res.returncode:
        raise RuntimeError(f"{label} exit {res.returncode}: {log.read_text(errors='replace')[-4600:]}")
    print(f"PASS {label}", flush=True)
    return log


def cache_snapshot(data: Path) -> dict[str, tuple[int, str]]:
    cache = data / "HDCache"
    require(cache.is_dir(), f"Native loader did not create {cache}")
    return {
        p.relative_to(cache).as_posix(): (p.stat().st_mtime_ns, hashlib.sha256(p.read_bytes()).hexdigest())
        for p in sorted(cache.rglob("*"))
        if p.is_file()
    }


def contact_sheet(preview: Path, destination: Path, source_size: tuple[int, int]) -> None:
    tiles = sorted(p for p in preview.glob("sample-*.png"))
    require(len(tiles) == 8, f"Expected eight paired previews; found {len(tiles)}")
    board = Image.new("RGB", (1160, 4 * 345 + 52), (24, 26, 31))
    ink = ImageDraw.Draw(board)
    ink.text(
        (15, 15),
        (
            "TEST FIXTURE A / B  |  left: stock   right: native HD   |  no original game artwork"
            f"   |   source pairs: {source_size[0]} x {source_size[1]}"
        ),
        fill=(248, 241, 210),
    )
    for i, tile in enumerate(tiles):
        x, y = (i // 4) * 580 + 10, (i % 4) * 345 + 46
        image = Image.open(tile).convert("RGBA")
        require(image.size == source_size, f"Unexpected size {image.size}: {tile.name}")
        image.thumbnail((555, 315), Image.Resampling.LANCZOS)
        board.paste(image, (x, y + 19), image.getchannel("A"))
        ink.text((x, y), tile.stem, fill=(236, 234, 229))
    board.save(destination, optimize=True)


def acceptance(work: Path, args: argparse.Namespace) -> None:
    import os

    source, output = work / "Data", work / "native-export"
    write_assets(source)
    before = digest_tree(source)
    env = {
        **os.environ,
        "SDL_VIDEODRIVER": "offscreen",
        "LIBGL_ALWAYS_SOFTWARE": "1",
        "PYTHONDONTWRITEBYTECODE": "1",
    }
    run_logged([args.probe, "--stock", source], work, "source-stock-native", env)
    run_logged(
        [args.cli, "--input", source, "--output", output, "--scale", 4, "--max-size", 4096],
        work,
        "native-remaster-cli",
        env,
    )
    require(digest_tree(source) == before, "native CLI modified originals")
    require(set(digest_tree(output)) == set(before), "native output inventory differs")
    run_logged([args.probe, "--stock", output], work, "target-stock-native", env)
    measurement = {
        "scope": "TEST FIXTURE A/B only; no original game assets",
        "environment": {
            "operating_system": platform.system(),
            "architecture": platform.machine(),
            "python": platform.python_version(),
            "numpy": np.__version__,
            "pillow": pillow_version,
            "native_probe": "SDL offscreen, software GL",
        },
        "thresholds": {
            "max_seam_distance": 1e-5,
            "max_closed_volume_fraction_delta": 0.02,
            "max_nearest_stock_vertex_ratio": 0.16,
            "soft_torso_multiplier": [4, 9],
            "hard_corner_max_angle_drift_deg": 0.01,
            "dome_max_radial_deviation": 0.01,
            "shoulder_max_distance_from_plane": 1e-5,
            "soft_normal_metrics": (
                "p95 adjacent face jump, p95 adjacent vertex shading normal step, "
                "and mean analytic radial error must decrease"
            ),
            "glow_matte_max_channel": 0,
            "glow_matte_min_pure_black_ratio": 1.0,
            "min_transparent_border_color_fraction": 0.90,
        },
    }
    measurement.update(independently_measure(source, output))
    measurement["texture"] = verify_texture(source, output)

    measurement["native_cache"] = _exercise_native_cache(work, args, source, output, env, before)
    if not args.no_visual:
        _verify_contact_sheet(work, args, source, output, env, measurement)
    (work / "TEST-FIXTURE-A-B-metrics.json").write_text(json.dumps(measurement, indent=2) + "\n")
    print(json.dumps(measurement, indent=2))


def _exercise_native_cache(
    work: Path,
    args: argparse.Namespace,
    source: Path,
    output: Path,
    env: dict[str, str],
    before: dict[str, str],
) -> dict:
    settings = work / "runtime-default.ini"  # Deliberately absent: exercise actual defaults.
    env["MU_CONFIG_FILE"] = str(settings)

    logs = {}
    logs["cold"] = _cache_stats(
        run_logged([args.probe, "--assert-cache", "cold", source], work, "native-cache-first", env)
    )
    first = cache_snapshot(source)
    require(first and len(first) == logs["cold"]["writes"], "Native first load cache count mismatch")
    live_assets = [
        source / B_ROSTER["model"],
        source / "Monster/fixture-eyes.OZJ",
        source / "Monster/fixture-wing.OZT",
    ]
    warm = run_logged(
        [args.probe, "--assert-cache", "warm", "--files", *live_assets], work, "native-cache-repeat", env
    )
    logs["warm"] = _cache_stats(warm)
    require(logs["warm"]["hits"] == len(live_assets), "Selected native assets did not all hit persistent cache")
    baked_boss = bmd.load(output / B_ROSTER["model"])
    expected_triangles = sum(len(m.faces) for m in baked_boss.meshes)
    require(
        f"meshes=3 triangles={expected_triangles}" in warm.read_text(),
        "In-game BMD cache output differs from offline CLI",
    )
    require(
        warm.read_text().count("width=512 height=512 mip=256 trilinear=1") == 2,
        "In-game HD textures lack complete first mip or trilinear minification",
    )
    require(cache_snapshot(source) == first, "Second process rewrote native cache instead of hitting it")

    disabled = work / "runtime-disabled.ini"
    disabled.write_text("[Render]\nHDRemaster=0\n")
    off = run_logged(
        [args.probe, "--assert-cache", "off", "--files", *live_assets],
        work,
        "native-cache-stock-switch",
        {**env, "MU_CONFIG_FILE": str(disabled)},
    )
    logs["off"] = _cache_stats(off)
    require(
        logs["off"]["hd"] == 0 and off.read_text().count("width=128 height=128 mip=0 trilinear=0") == 2,
        "HDRemaster=0 did not produce stock width and disabled HD filters",
    )
    require(cache_snapshot(source) == first, "Stock mode changed cache")
    live = {k: v for k, v in digest_tree(source).items() if not k.startswith("HDCache/")}
    require(live == before, "native cache run modified originals")

    damaged = _verify_cached_payloads(source, output, first)
    bytes_before = damaged.read_bytes()
    damaged.write_bytes(b"TEST CACHE CORRUPTION")
    repair = run_logged(
        [args.probe, "--assert-cache", "cold", "--files", live_assets[1]], work, "native-cache-rebuild-corrupt", env
    )
    logs["corrupt_rebuild"] = _cache_stats(repair)
    require(
        damaged.read_bytes() == bytes_before and logs["corrupt_rebuild"]["writes"] == 1,
        "Corrupt cache payload was not re-derived",
    )

    _verify_cache_input_invalidation(work, args, env, source, before, live_assets, logs)
    return {"initial_payloads": len(first), "checks": logs}


def _verify_cached_payloads(source: Path, output: Path, first: dict[str, tuple[int, str]]) -> Path:
    payloads = {}
    for name in first:
        path = source / "HDCache" / name
        data = path.read_bytes()
        require(data[:8] == b"MUHDC001" and len(data) >= 40, f"Unexpected cache header: {path}")
        require(struct.unpack_from("<Q", data, 16)[0] == len(data) - 40, f"Cache payload size mismatch: {path}")
        payloads.setdefault(data[40:], []).append(path)
    for relative in (B_ROSTER["model"], "Monster/fixture-wing.OZT"):
        require(
            (output / relative).read_bytes() in payloads,
            f"Cached native payload and offline CLI bytes differ: {relative}",
        )
    baked_eye = (output / "Monster/fixture-eyes.OZJ").read_bytes()
    require(baked_eye in payloads, "Cached eye bytes differ from offline native CLI output")
    return payloads[baked_eye][0]


def _cache_stats(log: Path) -> dict[str, int]:
    values = re.search(r"cache hits=(\d+) builds=(\d+) writes=(\d+) fallbacks=(\d+) hd=(\d+)", log.read_text())
    require(values is not None, "Probe did not print production cache statistics")
    return dict(zip(("hits", "builds", "writes", "fallbacks", "hd"), map(int, values.groups())))


def _verify_cache_input_invalidation(
    work: Path,
    args: argparse.Namespace,
    env: dict[str, str],
    source: Path,
    before: dict[str, str],
    live_assets: list[Path],
    logs: dict,
) -> None:
    # Change the source bytes in one disposable test texture without changing its
    # valid JPEG payload. The source identity must invalidate exactly that entry.
    eye = live_assets[1]
    original_eye = eye.read_bytes()
    try:
        eye.write_bytes(bytes((original_eye[0] ^ 1,)) + original_eye[1:])
        change = run_logged(
            [args.probe, "--assert-cache", "cold", "--files", eye], work, "native-cache-rebuild-source-changed", env
        )
        logs["changed_source"] = _cache_stats(change)
        require(logs["changed_source"]["writes"] == 1, "Modified input did not produce one fresh cache entry")
    finally:
        eye.write_bytes(original_eye)
    shared = source / "Player/Player.bmd"
    stock_rig = shared.read_bytes()
    try:
        # Mutate the v10 model name only; the Player rig's geometry and
        # animation are untouched but its byte identity must re-key all parts.
        shared.write_bytes(stock_rig[:4] + b"t" + stock_rig[5:])
        change = run_logged(
            [args.probe, "--assert-cache", "cold", "--files", *canonical_a_paths(source)],
            work,
            "native-cache-rebuild-shared-rig-changed",
            env,
        )
        logs["changed_player_rig"] = _cache_stats(change)
        require(
            logs["changed_player_rig"]["writes"] == 3, "Modified Player rig did not invalidate all modular parts"
        )
    finally:
        shared.write_bytes(stock_rig)
    require(
        {k: v for k, v in digest_tree(source).items() if not k.startswith("HDCache/")} == before,
        "fixture originals not restored after cache invalidation test",
    )


def _verify_contact_sheet(
    work: Path,
    args: argparse.Namespace,
    source: Path,
    output: Path,
    env: dict[str, str],
    measurement: dict,
) -> None:
    version = subprocess.check_output([args.blender, "--version"], text=True, encoding="utf-8").splitlines()[0]
    require(version.split()[:2] == ["Blender", "4.3.2"], f"Expected Blender 4.3.2, found {version}")
    preview = work / "TEST-FIXTURE-A-B-comparisons"
    preview.mkdir()
    options = preview / "run.json"
    options.write_text(
        json.dumps(
            {
                "original": str(source),
                "remastered": str(output),
                "samples": [A_ROSTER, B_ROSTER],
                "resolution_percentage": 100 if args.full_hd else 50,
            },
            indent=2,
        )
        + "\n"
    )
    run_logged(
        [
            args.blender,
            "--background",
            "--factory-startup",
            "--threads",
            2,
            "--python-exit-code",
            1,
            "--python",
            HERE / "tests/native_sample_visual.py",
            "--",
            options,
        ],
        work,
        "blender-native-fixture-A-B",
        env,
    )
    source_size = (1920, 1080) if args.full_hd else (960, 540)
    contact_sheet(preview, preview / "TEST-FIXTURE-A-B-contact-sheet.png", source_size)
    measurement["environment"]["blender"] = version
    measurement["previews"] = {
        "pairs": json.loads((preview / "comparison.json").read_text()),
        "thresholds": json.loads((preview / "thresholds.json").read_text()),
        "dimensions_px": list(source_size),
        "contact_sheet": "TEST-FIXTURE-A-B-contact-sheet.png",
    }


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--probe", type=Path, required=True)
    p.add_argument("--cli", type=Path, required=True)
    p.add_argument("--blender", default="blender")
    p.add_argument("--keep", type=Path)
    p.add_argument(
        "--full-hd", action="store_true", help="Render 1920×1080 pairs instead of the 960×540 CTest default"
    )
    p.add_argument("--no-visual", action="store_true", help="Run native gauges only")
    args = p.parse_args()
    args.probe = args.probe.resolve(strict=True)
    args.cli = args.cli.resolve(strict=True)
    if args.keep:
        work = args.keep.resolve()
        work.mkdir()
        acceptance(work, args)
    else:
        with tempfile.TemporaryDirectory(prefix="mu-hd-test-fixture-ab-") as work:
            acceptance(Path(work), args)


if __name__ == "__main__":
    main()
