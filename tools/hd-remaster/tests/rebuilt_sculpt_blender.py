"""Artist brush/crease/rig regression on synthetic fixtures, separate from actual client evidence."""

from __future__ import annotations

from pathlib import Path
import math
import sys

HERE = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(HERE / "remodel"), str(HERE), str(HERE / "tests")]
from mathutils import Vector
import bmd
from test_geometry import fixture
from sculpt_blender import refine, check


def exercise() -> None:
    from dataclasses import replace

    original = fixture()
    span = memoryview(b"")
    anim = bmd.Model(
        10,
        b"source".ljust(32, b"\0"),
        [original],
        (),
        (bmd.Bone(False, -1, b"Bip01 Head", ()), bmd.Bone(False, -1, b"rig", ())),
        span,
    )
    hair, stats, cert = refine(
        original, anim, [bmd.IDENTITY] * 2, "Player/HelmClass07.bmd", "RFighter_Hair.tga", None
    )
    assert stats["hair_back_faces"] == 2 and stats["hair_rim_faces"] > 0 and stats["layered_hair_keels"] > 0, stats
    assert min(v.position[2] for v in hair.vertices) < 0
    check(anim, replace(anim, meshes=[hair]), [bmd.IDENTITY] * 2, [cert])
    plate, stats, cert = refine(original, anim, [bmd.IDENTITY] * 2, "Item/Axe01.bmd", "Axes02.jpg", None)
    assert stats["edge_return_sites"] > 0 and len(plate.faces) > len(original.faces) * 4
    check(anim, replace(anim, meshes=[plate]), [bmd.IDENTITY] * 2, [cert])
    src = fixture(joint=True)
    out, stats, cert = refine(src, anim, [bmd.IDENTITY] * 2, "NPC/Test.bmd", "robe.jpg", None)
    assert stats["joint_faces_protected"] == 1
    # A moving joint cannot steal a vertex. For every tested arbitrary owner
    # transform, the measured offset must be bounded by that sample's local envelope.
    for key in range(91):
        mats = [
            bmd._euler_matrix((key * 0.013, key * 0.017, -key * 0.022), (key * 0.2, 3.0, 1.0)),
            bmd._euler_matrix((-key * 0.011, -key * 0.071, key * 0.037), (key * 0.32, -8.0, key * 0.03)),
        ]
        for u, (fi, w, limit) in zip(out.vertices[len(src.vertices) :], cert):
            face = src.faces[fi]
            vv = [src.vertices[i] for i in face.vertices]
            assert all(v.node == u.node for v, t in zip(vv, w) if t > 0)
            actual = bmd.transform_point(mats[u.node], u.position)
            dest = [bmd.transform_point(mats[v.node], v.position) for v in vv]
            expected = tuple(sum(p[d] * t for p, t in zip(dest, w)) for d in range(3))
            assert math.dist(actual, expected) < limit + 2e-5
    print("hair thickness, rim continuity, edge band geometry, 91 articulated poses and single-node ancestry: PASS")


if __name__ == "__main__":
    exercise()
