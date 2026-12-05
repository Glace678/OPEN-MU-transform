"""Rigid-owner surface reconstruction and UV-space geometry baking; Blender 4.3.2.
Jobs run on independent assets; no arbitrary source animation is rewritten.
"""

from __future__ import annotations
from collections.abc import Sequence

import json
import math
import hashlib
import sys
from collections import Counter, defaultdict
from dataclasses import replace
from pathlib import Path
from functools import lru_cache

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
import bmd
import geometry as legacy
from profiles import FACE_UV, landmarks, role, shape


def norm(v: Vector) -> Vector:
    return v.normalized() if v.length_squared > 1e-17 else Vector((0, 0, 1))


def edge(a: int, b: int) -> tuple[int, int]:
    return (a, b) if a < b else (b, a)


@lru_cache(maxsize=64)
def signal_map(path: Path, guide: Path | None = None) -> tuple[np.ndarray, np.ndarray] | None:
    if not path:
        return None
    from PIL import Image, ImageFilter
    from surface import read_source

    a = read_source(Path(path)).convert("L").resize((96, 96), Image.Resampling.BILINEAR)
    raw = np.asarray(a).astype(np.float32) / 255
    fine = (raw - np.asarray(a.filter(ImageFilter.GaussianBlur(1.4))).astype(np.float32) / 255) * 3
    if guide and Path(guide).is_file():
        # Registered artist detail is a local signal, not a new UV unwrap. The
        # original controls the shape if low frequencies disagree.
        g = Image.open(guide).convert("L").resize((96, 96), Image.Resampling.LANCZOS)
        greys = np.asarray(g, np.float32) / 255
        lo = np.asarray(g.filter(ImageFilter.GaussianBlur(1.4)), np.float32) / 255
        agreement = np.clip(1 - 4 * np.abs(raw - lo), 0, 1)
        fine += np.clip((greys - lo) * 3, -0.6, 0.6) * agreement * 0.50
    return raw, fine


def sample_signal(signal: tuple[np.ndarray, np.ndarray] | None, uv: tuple[float, float]) -> tuple[float, float]:
    if signal is None:
        return 0.5, 0.0
    x = int((uv[0] % 1) * 96) % 96
    y = int((uv[1] % 1) * 96) % 96
    return float(signal[0][y, x]), float(signal[1][y, x])


def bary_2d(q: Sequence[float], v: Sequence[Sequence[float]]) -> tuple[float, float, float] | None:
    a, b, c = v
    d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
    if abs(d) < 1.0e-10:
        return None
    x = ((b[1] - c[1]) * (q[0] - c[0]) + (c[0] - b[0]) * (q[1] - c[1])) / d
    y = ((c[1] - a[1]) * (q[0] - c[0]) + (a[0] - c[0]) * (q[1] - c[1])) / d
    return (x, y, 1 - x - y)


def interp(v: Sequence[Sequence[float]], w: Sequence[float]) -> tuple[float, ...]:
    return tuple(sum(row[k] * weight for row, weight in zip(v, w)) for k in range(len(v[0])))


def refine(
    mesh: bmd.Mesh,
    anim: bmd.Model,
    world: Sequence[bmd.Matrix],
    rel: str,
    tex: str,
    signal: tuple[np.ndarray, np.ndarray] | None,
) -> tuple[bmd.Mesh, dict, list]:
    faces = list(legacy.triangles(mesh.faces))
    start = len(mesh.vertices)
    Vs = list(mesh.vertices)
    Ns = list(mesh.normals)
    Us = list(mesh.uvs)
    Fs = []
    if not faces:
        return mesh, {}, []
    V = [Vector(bmd.transform_point(world[v.node], v.position)) for v in Vs]
    N = [norm(Vector(bmd.transform_normal(world[n.node], n.normal))) for n in Ns]
    node = [v.node for v in Vs]
    bounds = {}
    for i, p in enumerate(V):
        if node[i] not in bounds:
            bounds[node[i]] = [list(p), list(p)]
        b = bounds[node[i]]
        for j in range(3):
            b[0][j] = min(b[0][j], p[j])
            b[1][j] = max(b[1][j], p[j])
    inc = defaultdict(list)
    FNs = []
    valid = []
    float_slivers = set()
    region = defaultdict(list)
    for fi, f in enumerate(faces):
        pts = [V[x] for x in f.vertices]
        cross = (pts[1] - pts[0]).cross(pts[2] - pts[0])
        # The native palette and mesh coordinates are singles. Subdividing a
        # source sliver narrower than a few dozen float ULPs can invert even a
        # mathematically exact midpoint after storing it back. Keep the entire
        # original face (and all its shared edges), not a degenerate fan.
        longest = max((pts[j] - pts[(j + 1) % 3]).length for j in range(3))
        magnitude = max(
            1.0, longest, *(abs(x) for p in pts for x in p), *(abs(x) for vi in f.vertices for x in Vs[vi].position)
        )
        safe = (
            cross.length > longest * magnitude * 1.3e-5
            and cross.length_squared > 1e-13
            and len(set(f.vertices)) == 3
        )
        if not safe and len(set(f.vertices)) == 3 and cross.length_squared > 1e-13:
            float_slivers.add(fi)
        FNs.append(norm(cross))
        valid.append(safe)
        for j in range(3):
            inc[edge(f.vertices[j], f.vertices[(j + 1) % 3])].append((fi, j))
    box = [(min(v[j] for v in V), max(v[j] for v in V)) for j in range(3)]
    diag = max(0.001, math.sqrt(sum((h - l) ** 2 for l, h in box)))
    rec = Counter()
    rec["source_faces"] = len(faces)
    # We never split an unsupported rigid joint edge; same-owner straight edge
    # splits are mathematically identical after *any* rigid palette matrix.
    # Fixed budgets include UV/normal seams rather than assuming number of vertices.
    cap = min(bmd.MAX_VERTICES - start, bmd.MAX_NORMALS - len(Ns), bmd.MAX_UVS - len(Us))
    eligible = [
        e for e, fs in inc.items() if e[0] != e[1] and node[e[0]] == node[e[1]] and all(valid[fi] for fi, _ in fs)
    ]
    eligible.sort(key=lambda e: (-(V[e[0]] - V[e[1]]).length_squared, e))
    eligible = set(eligible[: max(0, min(cap // 2, (bmd.MAX_FACES - len(faces)) // 4))])
    parents = []
    card_faces = []
    mids = {}
    uvindex = {uv: i for i, uv in enumerate(Us)}
    normindex = {}
    witnesses = []

    def uv_id(uv):
        uv = tuple(uv)
        if uv not in uvindex:
            uvindex[uv] = len(Us)
            Us.append(uv)
        return uvindex[uv]

    def normal_id(vi, no):
        ni = node[vi] if vi < start else Vs[vi].node
        local = tuple(bmd.inverse_normal(world[ni], tuple(norm(no))))
        key = (vi, *(round(x, 5) for x in local))
        if key not in normindex:
            normindex[key] = len(Ns)
            Ns.append(bmd.Normal(ni, local, vi))
        return normindex[key]

    def new_vertex(owner, pos, fi, weights, base, limit, typ):
        # Add a rotated *vector* to the exact barycenter in local bone space.
        # Inverting an absolute float32 coordinate loses low bits on translated bones.
        tri = faces[fi]
        local = interp([mesh.vertices[i].position for i in tri.vertices], weights)
        change = pos - base
        if change.length > limit:
            change = change.normalized() * limit
        delta = bmd.inverse_normal(world[owner], change)
        final = tuple(a + b for a, b in zip(local, delta))
        vi = len(Vs)
        Vs.append(bmd.Vertex(owner, final))
        V.append(Vector(bmd.transform_point(world[owner], final)))
        witnesses.append((fi, weights, limit))
        rec[typ] += 1
        return vi

    for e in sorted(eligible):
        a, b = e
        p = (V[a] + V[b]) * 0.5
        dp = Vector((0, 0, 0))
        ad = inc[e]
        fd, j = ad[0]
        f = faces[fd]
        w = tuple(0.5 if k in e else 0 for k in f.vertices)
        if (
            len(ad) == 2
            and FNs[ad[0][0]].dot(FNs[ad[1][0]]) > 0.67
            and all(len({node[k] for k in faces[ix].vertices}) == 1 for ix, _ in ad)
        ):
            dirs = []
            for v in (a, b):
                local = [N[faces[ix].normals[faces[ix].vertices.index(v)]] for ix, _ in ad]
                if local[0].dot(local[1]) < 0.85:
                    break
                dirs.append(norm(local[0] + local[1]))
            if len(dirs) == 2:
                delta = V[b] - V[a]
                dp = (dirs[1] * delta.dot(dirs[1]) - dirs[0] * delta.dot(dirs[0])) * 0.125
        length = (V[b] - V[a]).length
        # Skinny adjacent authored faces must not be turned inside-out.
        alts = [
            ((V[faces[i].vertices[(j + 2) % 3]] - V[a]).cross(V[b] - V[a])).length / max(length, 0.00001)
            for i, j in ad
        ]
        limit = min(length * 0.09, diag * 0.011, min(alts) * 0.065)
        if dp.length > limit:
            dp = norm(dp) * limit
        mids[e] = new_vertex(node[a], p + dp, fd, w, p, limit, "edge_samples")
    for fi, f in enumerate(faces):
        ids = f.vertices
        nids = f.normals
        if not valid[fi]:
            Fs.append(f)
            parents.append(fi)
            rec["source_float_sliver_locked" if fi in float_slivers else "source_degenerate"] += 1
            continue
        points = [V[v] for v in ids]
        normals = [N[v] for v in nids]
        uv = [mesh.uvs[u] for u in f.uvs]
        ns = {node[k] for k in ids}
        same = len(ns) == 1
        ring = []
        for j in range(3):
            w = tuple(float(i == j) for i in range(3))
            ring.append((ids[j], nids[j], f.uvs[j], w))
            k = (j + 1) % 3
            e = edge(ids[j], ids[k])
            if e in mids:
                w = tuple(0.5 if i in (j, k) else 0 for i in range(3))
                ring.append((mids[e], normal_id(mids[e], normals[j] + normals[k]), uv_id(interp(uv, w)), w))
        if (
            not same
            or len(Fs) + len(faces) - fi + len(ring) + 8 >= bmd.MAX_FACES
            or len(Vs) + 8 >= bmd.MAX_VERTICES
            or len(Ns) + 8 >= bmd.MAX_NORMALS
            or len(Us) + 8 >= bmd.MAX_UVS
        ):
            # Conforming legacy transition templates (do NOT fan a collinear edge).
            by = {tuple(x[3]): x for x in ring}
            allw = [
                (1.0, 0.0, 0.0),
                (0.0, 1.0, 0.0),
                (0.0, 0.0, 1.0),
                (0.5, 0.5, 0.0),
                (0.0, 0.5, 0.5),
                (0.5, 0.0, 0.5),
            ]
            for a, b, c in legacy.templates([m is not None for m in [by.get(w) for w in allw[3:]]]):
                t = [by[allw[k]] for k in (a, b, c)]
                Fs.append(bmd.Face(*(tuple(y[k] for y in t) for k in range(3))))
                parents.append(fi)
            if not same:
                rec["joint_faces_protected"] += 1
            continue
        owner = next(iter(ns))
        bone = anim.bones[owner].name.split(b"\0")[0].decode("latin1") if owner < len(anim.bones) else ""
        kind = role(rel, tex, bone)
        bounds_n = bounds[owner]
        extent = [max(b - a, 0.001) for a, b in zip(*bounds_n)]
        # Axial span per rigid piece; prevent an entire NPC or oversized bounding box driving face relief.
        scale = min(diag * 0.65, max(extent))
        alt = (points[1] - points[0]).cross(points[2] - points[0]).length / max(
            0.001, max((points[k] - points[(k + 1) % 3]).length for k in range(3))
        )
        texstem = Path(tex).stem.lower()
        cuv = interp(uv, (1 / 3, 1 / 3, 1 / 3))
        cfg = FACE_UV.get(texstem)
        dedicated = kind == "hair"
        if kind == "face" and cfg and "helmclass" in rel.lower():
            cx, cy, rx, dy = cfg
            ut, vt = cuv
            if (
                ut > 0.49
                and vt < 0.25
                and (vt < cy - 0.025 or abs(ut - cx) > rx * 1.25)
                and sample_signal(signal, cuv)[0] < 0.41
            ):
                kind = "hair"

        def site(w):
            pos = Vector(interp(points, w))
            tu = interp(uv, w)
            nsurf = norm(Vector(interp(normals, w)))
            axis = tuple((pos[d] - bounds_n[0][d]) * 2 / extent[d] - 1 for d in range(3))
            tone, fine = sample_signal(signal, tu)
            h = shape(kind, tex, tu, axis, max(0, -nsurf.y), tone, fine, min(w)) * scale
            limit = min(diag * 0.012, alt * max(0.02, min(w) * 0.8), scale * 0.085)
            h = max(-limit, min(limit, h))
            result = pos + nsurf * h
            vi = new_vertex(owner, result, fi, w, pos, limit, kind + "_sculpts")
            return (vi, normal_id(vi, nsurf), uv_id(tu), w)

        center = site((1 / 3, 1 / 3, 1 / 3))
        triangles = [[ring[j], ring[(j + 1) % len(ring)], center] for j in range(len(ring))]

        # Insert explicit parallel bevel/hem cuts and a tapering hair keel.
        # These are displaced interior geometry, not vertex-normal smoothing.
        def insert(w, tag):
            if (
                min(bmd.MAX_VERTICES - len(Vs), bmd.MAX_NORMALS - len(Ns), bmd.MAX_UVS - len(Us)) < 14
                or len(Fs) + len(triangles) + len(faces) - fi + 5 >= bmd.MAX_FACES
            ):
                return False
            for j, t in enumerate(triangles):
                sub = bary_2d(w[:2], [q[3][:2] for q in t])
                if sub and min(sub) > 0.068:
                    x = site(w)
                    triangles[j : j + 1] = [[t[k], t[(k + 1) % 3], x] for k in range(3)]
                    rec[tag] += 1
                    return True
            return False

        if kind in ("edge", "plate", "cloth", "leather"):
            suitable = []
            for j in range(3):
                indices = inc[edge(ids[j], ids[(j + 1) % 3])]
                hard = len(indices) == 1 or (
                    len(indices) == 2 and FNs[indices[0][0]].dot(FNs[indices[1][0]]) < 0.64
                )
                if hard:
                    suitable.append(((points[j] - points[(j + 1) % 3]).length, j))
            if suitable:
                _, j = max(suitable)
                for f0 in (0.27, 0.68):
                    w = [0.0, 0.0, 0.0]
                    w[j] = f0
                    w[(j + 1) % 3] = 0.89 - f0
                    w[(j + 2) % 3] = 0.11
                    insert(tuple(w), "edge_return_sites")
        if kind == "hair":
            for w in ((0.65, 0.20, 0.15), (0.16, 0.47, 0.37)):
                insert(w, "layered_hair_keels")
            if dedicated:
                card_faces.append(fi)
        if kind == "face":
            minx, miny = min(x[0] for x in uv), min(x[1] for x in uv)
            maxx, maxy = max(x[0] for x in uv), max(x[1] for x in uv)
            candidates = landmarks(tex)
            for loc in candidates:
                if not (minx < loc[0] < maxx and miny < loc[1] < maxy):
                    continue
                w = bary_2d(loc, uv)
                if not w or min(w) < 0.024:
                    continue
                if (
                    min(bmd.MAX_VERTICES - len(Vs), bmd.MAX_NORMALS - len(Ns), bmd.MAX_UVS - len(Us)) < 12
                    or len(Fs) + len(triangles) + len(faces) - fi + 4 >= bmd.MAX_FACES
                ):
                    break
                insert(w, "facial_loop_sites")
        for t in triangles:
            Fs.append(bmd.Face(*(tuple(x[i] for x in t) for i in range(3))))
            parents.append(fi)
    # Protect winding before adding deliberately reversed hair-card back surfaces.
    # Flatten implicated samples globally, not just one side of a shared edge.
    # Rigid centres and edge samples have convex source ancestry, so resetting
    # an entire implicated set to its chord cannot introduce a seam.
    for attempt in range(8):
        bad = set()
        for f, fi in zip(Fs, parents):
            if not valid[fi]:
                continue
            a, b, c = (V[k] for k in f.vertices)
            if (b - a).cross(c - a).dot(FNs[fi]) < -1.0e-8:
                bad.update(v for v in f.vertices if v >= start)
        if not bad:
            break
        for vi in bad:
            fi, w, lim = witnesses[vi - start]
            ids = faces[fi].vertices
            pos = interp([mesh.vertices[i].position for i in ids], w)
            vs = Vs[vi]
            Vs[vi] = replace(vs, position=pos)
            V[vi] = Vector(bmd.transform_point(world[vs.node], pos))
        rec["winding_rescues"] += len(bad)
    else:
        raise ValueError("unresolved child orientation")
    # Back the original opaque/alpha hair cards with a shallow inward sheet;
    # the original front seam stays exactly where the game authored it. Only
    # homogeneous rigid faces and their genuinely open outer boundary qualify.
    cardset = set(card_faces)
    if cardset and any(len(adj) == 1 and adj[0][0] in cardset for adj in inc.values()):
        backedges = defaultdict(list)
        backverts = {}
        cardowners = {idx for fi in cardset for idx in faces[fi].vertices}
        enough = (
            len(Vs) + len(cardowners) < bmd.MAX_VERTICES
            and len(Ns) + 7 * len(cardowners) < bmd.MAX_NORMALS
            and len(Fs) + 7 * len(cardset) < bmd.MAX_FACES
        )
        if enough:
            for fi in sorted(cardset):
                f = faces[fi]
                corner = []
                for j, vi in enumerate(f.vertices):
                    other = f.vertices[(j + 1) % 3]
                    backedges[edge(vi, other)].append((fi, j))
                    if vi not in backverts:
                        n = N[f.normals[j]]
                        depth = min(diag * 0.004, (V[vi] - V[other]).length * 0.045)
                        w = tuple(float(k == j) for k in range(3))
                        backverts[vi] = new_vertex(
                            node[vi], V[vi] - n * depth, fi, w, V[vi], depth, "hair_back_vertices"
                        )
                    hi = backverts[vi]
                    corner.append((hi, normal_id(hi, -N[f.normals[j]]), f.uvs[j]))
                Fs.append(bmd.Face(*(tuple(x[i] for x in reversed(corner)) for i in range(3))))
                rec["hair_back_faces"] += 1
            for e, adj in backedges.items():
                if len(adj) != 1 or len(inc[e]) != 1:
                    continue
                fi, j = adj[0]
                f = faces[fi]
                k = (j + 1) % 3
                a, b = f.vertices[j], f.vertices[k]
                ba, bb = backverts[a], backverts[b]
                ua, ub = f.uvs[j], f.uvs[k]
                normal = norm((V[a] - V[b]).cross(V[bb] - V[b]))
                loop = [(b, ub)]
                if e in mids:
                    loop.append((mids[e], uv_id(interp([mesh.uvs[ua], mesh.uvs[ub]], (0.5, 0.5)))))
                loop += [(a, ua), (ba, ua), (bb, ub)]
                # Start fan from an inner rim vertex to avoid collinear front halves.
                loop = loop[-1:] + loop[:-1]
                for k in range(1, len(loop) - 1):
                    t = [loop[0], loop[k], loop[k + 1]]
                    Fs.append(
                        bmd.Face(
                            tuple(x[0] for x in t),
                            tuple(normal_id(x[0], normal) for x in t),
                            tuple(x[1] for x in t),
                        )
                    )
                    rec["hair_rim_faces"] += 1
    if any((len(Vs) > bmd.MAX_VERTICES, len(Ns) > bmd.MAX_NORMALS, len(Us) > bmd.MAX_UVS, len(Fs) > bmd.MAX_FACES)):
        raise ValueError("tessellation would overflow signed/scratch ABI")
    # Reorient generated normals to the actual sculpt, preserving all legacy
    # normals and distinct shading sides of sharp edges and UV discontinuities.
    accum = defaultdict(lambda: Vector((0, 0, 0)))
    for f in Fs:
        if min(f.vertices) < start and max(f.vertices) < start:
            continue
        a, b, c = (V[i] for i in f.vertices)
        n = (b - a).cross(c - a)
        for k in f.normals:
            if k >= len(mesh.normals):
                accum[k] += n
    for k, n in accum.items():
        if n.length_squared < 1e-14:
            continue
        raw = Ns[k]
        authored = Vector(bmd.transform_normal(world[raw.node], raw.normal))
        n.normalize()
        if authored.dot(n) < 0:
            n.negate()
        Ns[k] = replace(raw, normal=tuple(bmd.inverse_normal(world[raw.node], norm(authored * 0.55 + n * 0.45))))
    new = replace(mesh, vertices=Vs, normals=Ns, uvs=Us, faces=Fs)
    rec["final_faces"] = len(Fs)
    rec["max_displacement_envelope"] = max((w[2] for w in witnesses), default=0)
    return new, dict(rec), witnesses


def bake(mesh: bmd.Mesh, world: Sequence[bmd.Matrix], out: Path, sculpt: dict = None) -> None:
    """Cast real ambient rays on the posed surface; rasterize AO/curvature into its own UVs."""
    from PIL import Image, ImageDraw

    faces = list(legacy.triangles(mesh.faces))
    if not faces:
        return
    pos = [Vector(bmd.transform_point(world[v.node], v.position)) for v in mesh.vertices]
    polys = [f.vertices for f in faces]
    # The low surface is the UV receiver; rays intersect actual final sculpted
    # triangles, including caps, hair rims and bevel returns.
    high = sculpt if sculpt is not None else mesh
    hp = [Vector(bmd.transform_point(world[v.node], v.position)) for v in high.vertices]
    tree = BVHTree.FromPolygons(hp, [f.vertices for f in legacy.triangles(high.faces)], all_triangles=True)
    edges = defaultdict(list)
    ns = []
    for i, f in enumerate(faces):
        a, b, c = (pos[j] for j in f.vertices)
        n = norm((b - a).cross(c - a))
        ns.append(n)
        for j in range(3):
            edges[edge(f.vertices[j], f.vertices[(j + 1) % 3])].append(i)
    curv = [0.0] * len(faces)
    for ad in edges.values():
        if len(ad) == 2:
            a, b = ad
            v = min(1, max(0, 1 - ns[a].dot(ns[b])) * 1.7)
            curv[a] = max(curv[a], v)
            curv[b] = max(curv[b], v)
    size = max((max(p[k] for p in pos) - min(p[k] for p in pos) for k in range(3)), default=0.0)
    canvas = Image.new("RGB", (128, 128), (255, 0, 0))
    draw = ImageDraw.Draw(canvas)
    for i, f in enumerate(faces):
        uv = [mesh.uvs[j] for j in f.uvs]
        if not all(0 <= x <= 1 and 0 <= y <= 1 for x, y in uv):
            continue
        pts = [pos[j] for j in f.vertices]
        p = (pts[0] + pts[1] + pts[2]) / 3
        n = ns[i]
        u = norm(n.cross(Vector((0, 0, 1)) if abs(n.z) < 0.8 else Vector((0, 1, 0))))
        v = n.cross(u)
        hit = 0
        for dx, dy in ((0.62, 0.34), (-0.34, 0.62), (-0.62, -0.34), (0.34, -0.62)):
            _, _, idx, _ = tree.ray_cast(p + n * size * 1e-4, norm(n * 0.8 + u * dx + v * dy), size * 0.075)
            hit += idx is not None
        draw.polygon(
            [(x * 127, y * 127) for x, y in uv], fill=(255 - round(hit / 4 * 255), round(curv[i] * 255), 255)
        )
    out.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out)


def check(src: bmd.Model, got: bmd.Model, pal: Sequence[bmd.Matrix], certs: Sequence) -> float:
    if (
        src.skeleton_bytes != got.skeleton_bytes
        or src.name != got.name
        or src.version != got.version
        or src.file_trailer != got.file_trailer
        or len(src.meshes) != len(got.meshes)
    ):
        raise ValueError("BMD source metadata, actions or rig changed")
    worst = 0.0
    for mesh, new, cert in zip(src.meshes, got.meshes, certs):
        n0 = len(mesh.vertices)
        if (
            mesh.vertices != new.vertices[:n0]
            or mesh.normals != new.normals[: len(mesh.normals)]
            or mesh.uvs != new.uvs[: len(mesh.uvs)]
            or mesh.texture != new.texture
            or mesh.texture_name != new.texture_name
        ):
            raise ValueError("changed original vertex, binding, UV, material or a join")
        faces = list(legacy.triangles(mesh.faces))
        if len(cert) != len(new.vertices) - n0:
            raise ValueError("missing barycentric ancestry")
        for vert, (i, w, limit) in zip(new.vertices[n0:], cert):
            orig = [mesh.vertices[j] for j in faces[i].vertices]
            if (
                abs(sum(w) - 1) > 1e-6
                or min(w) < -1e-8
                or any(v.node != vert.node for v, b in zip(orig, w) if b > 1e-8)
            ):
                raise ValueError("non-convex/wrong-node transfer")
            dx = math.dist(vert.position, interp([v.position for v in orig], w))
            if dx > limit + max(1, max(abs(v) for v in vert.position)) * 4.0e-6:
                raise ValueError(f"off-envelope sculpt face={i} delta={dx} limit={limit}")
            worst = max(worst, dx)
        for j, normal in enumerate(new.normals[len(mesh.normals) :]):
            if new.vertices[normal.bind_vertex].node != normal.node:
                raise ValueError("normal/vertex node mismatch")
    return worst


def run(plan: dict) -> None:
    if bpy.app.version != (4, 3, 2):
        raise ValueError("Blender 4.3.2 is required")
    root, out, maps = map(Path, (plan["root"], plan["out"], plan["maps"]))
    data = json.loads(Path(plan["catalog"]).read_text())
    canonical = {p.lower(): p for p in data}
    player = bmd.load(root / canonical["player/player.bmd"])
    for rel in plan["models"]:
        row = data[rel]
        src = bmd.load(root / rel)
        stem = Path(rel).stem.lower()
        external = rel.lower().startswith("player/") and legacy.PLAYER_PART.fullmatch(stem)
        anim = player if external else src
        world = bmd.pose(anim)
        protected = set()
        if rel.lower().startswith("monster/monster") and stem[7:].isdecimal():
            idx = int(stem[7:])
            protected = legacy.BUILTIN_WAVE_MESHES.get(idx, set()) | legacy.BUILTIN_CLOTH_MESHES.get(idx, set())
        if rel.lower().startswith("player/"):
            protected = legacy.PLAYER_CLOTH_MESHES.get(stem, set())
        new = []
        rec = []
        cert = []
        for i, m in enumerate(src.meshes):
            slot = row["slots"][m.texture]
            texture = next((x.get("resolved") for x in slot["routes"] if x.get("resolved")), None)
            guide = (
                (Path(plan["references"]) / Path(texture).with_suffix(".png"))
                if texture and plan.get("references")
                else None
            )
            sig = signal_map(str(root / texture) if texture else "", str(guide) if guide else None)
            if i in protected:
                mesh, r, w = m, {"locked_procedural_slot": True}, []
            else:
                mesh, r, w = refine(m, anim, world, rel, slot["name"], sig)
            if texture:
                bh = hashlib.sha256((rel + "#" + str(i)).encode()).hexdigest()[:20]
                bake(m, world, maps / texture / (bh + ".png"), mesh)
            new.append(mesh)
            rec.append(r)
            cert.append(w)
        raw = bmd.encode(replace(src, meshes=new))
        got = bmd.decode(raw)
        maximum = check(src, got, world, cert)
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(raw)
        log = {
            "path": rel,
            "source": sum(sum(len(f.vertices) - 2 for f in m.faces) for m in src.meshes),
            "result": sum(len(m.faces) for m in got.meshes),
            "original_skeleton_sha256": row["skeleton"],
            "output_skeleton_sha256": hashlib.sha256(got.skeleton_bytes).hexdigest(),
            "max_world_deviation_bound": maximum,
            "external_player_palette": bool(external),
            "output_sha256": hashlib.sha256(raw).hexdigest(),
            "mesh_audit": rec,
        }
        with Path(plan["journal"]).open("a") as fp:
            fp.write(json.dumps(log, separators=(",", ":")) + "\n")


if __name__ == "__main__":
    run(json.loads(Path(sys.argv[sys.argv.index("--") + 1]).read_text()))
