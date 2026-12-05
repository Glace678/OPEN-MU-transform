"""Mathematical geometry contract tests, not original game asset fixtures.

blender --background --factory-startup --threads 1 --python-exit-code 1 \
  --python tools/hd-remaster/tests/test_geometry.py
"""

from __future__ import annotations

from dataclasses import replace
import math
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import bmd
import geometry
from mathutils import Vector


def fixture(*, joint: bool = False, uv_seam: bool = False, hard: bool = False, quad: bool = False) -> bmd.Mesh:
    points = ((0, 0, 0), (2, 0, 0), (2, 2, 0.2), (0, 2, 0))
    verts = [bmd.Vertex(int(joint and i == 3), v) for i, v in enumerate(points)]
    norms = [
        bmd.Normal(v.node, tuple(Vector((0.08 * (i - 2), -0.1 * (i - 1), 1)).normalized()), i)
        for i, v in enumerate(verts)
    ]
    uvs = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
    f1 = bmd.Face((0, 1, 2), (0, 1, 2), (0, 1, 2))
    f2 = bmd.Face((0, 2, 3), (0, 2, 3), (0, 2, 3))
    if uv_seam:
        uvs.append((0.1, 0.0))
        f2 = replace(f2, uvs=(4, 2, 3))
    if hard:
        norms.append(bmd.Normal(0, (1.0, 0, 0), 0))
        f2 = replace(f2, normals=(4, 2, 3))
    faces = [bmd.Face((0, 1, 2, 3), (0, 1, 2, 3), (0, 1, 2, 3))] if quad else [f1, f2]
    return bmd.Mesh(verts, norms, uvs, faces, 0, b'x.jpg'.ljust(32, b'\0'))


class GeometryContract(unittest.TestCase):
    def test_winding_for_all_templates(self) -> None:
        points = [Vector(v) for v in ((0, 0, 0), (2, 0, 0), (0, 2, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0))]
        for mask in range(8):
            selected = [bool(mask & (1 << i)) for i in range(3)]
            children = geometry.templates(selected)
            self.assertEqual(len(children), 1 + sum(selected))
            area = [geometry.triangle_area_vector([points[i] for i in part]).z for part in children]
            self.assertTrue(all(a > 0 for a in area))
            self.assertEqual(sum(area), 4.0)

    def test_open_boundary_is_original_and_interior_split_is_shared(self) -> None:
        mesh = fixture()
        mat = ((0.0, -1.0, 0.0, 3.0), (1.0, 0.0, 0.0, 4.0), (0.0, 0.0, 1.0, 5.0))
        refined, report = geometry.refine_mesh(mesh, [mat], 2)
        self.assertEqual(report['split_edges'], 1)
        self.assertEqual(report['locks']['open_or_nonmanifold'], 4)
        self.assertEqual(refined.vertices[:4], mesh.vertices)
        self.assertEqual(refined.normals[:4], mesh.normals)
        self.assertEqual(refined.uvs, mesh.uvs + [(0.5, 0.5)])
        self.assertEqual(len(refined.faces), 4)
        self.assertTrue(all(4 in face.vertices for face in refined.faces))
        self.assertEqual(refined.normals[4].bind_vertex, 4)
        self.assertEqual(refined.normals[4].node, refined.vertices[4].node)
        self.assertAlmostEqual(Vector(refined.normals[4].normal).length, 1.0, places=6)
        self.assertEqual(geometry._local_bounds(refined.vertices), geometry._local_bounds(mesh.vertices))
        self.assertGreater(report['max_rest_delta'], 0.0)
        self.assertLess(report['max_rest_delta'], report['rest_diagonal'] * geometry.MAX_GLOBAL_DISPLACEMENT + 1e-5)
        self.assertEqual(geometry.refine_mesh(mesh, [mat], 2), (refined, report))

    def test_joint_uv_and_authored_crease_are_not_touched(self) -> None:
        for lock, condition in [('rigid_joint', 'joint'), ('uv_seam', 'uv_seam'), ('authored_crease', 'hard')]:
            with self.subTest(lock=lock):
                mesh = fixture(**{condition: True})
                refined, report = geometry.refine_mesh(mesh, [bmd.IDENTITY, bmd.IDENTITY], 14)
                self.assertEqual(refined, mesh)
                self.assertEqual(report['locks'][lock], 1)

    def test_quad_native_diagonal_and_budget(self) -> None:
        mesh = fixture(quad=True)
        refined, stats = geometry.refine_mesh(mesh, [bmd.IDENTITY], 1)
        self.assertEqual(stats['split_edges'], 0)
        self.assertEqual(stats['quads'], 1)
        self.assertEqual(refined.vertices, mesh.vertices)
        self.assertEqual([f.vertices for f in refined.faces], [(0, 1, 2), (0, 2, 3)])

    def test_opt_in_growth_budget_caps_edges_before_build(self) -> None:
        def track(n):
            return memoryview(bmd.VEC3.pack(*n))

        root = bmd.Bone(False, -1, b'root', (bmd.Track(track((0.0, 0.0, 0.0)), track((0.0, 0.0, 0.0))),))
        model = bmd.Model(
            10, b'growth_budget', [fixture()], (bmd.Action(1, False, memoryview(b'')),), (root,), memoryview(b'')
        )
        unchanged, first = geometry.remaster_model(model, max_triangle_growth_factor=1.5)
        self.assertEqual(unchanged.meshes, model.meshes)
        self.assertEqual(first['meshes'][0]['locks']['budget'], 1)
        _, refined = geometry.remaster_model(model, max_triangle_growth_factor=2)
        self.assertEqual(refined['triangles_after'], 4)
        self.assertEqual(refined['meshes'][0]['split_edges'], 1)
        with self.assertRaises(ValueError):
            geometry.remaster_model(model, max_triangle_growth_factor=0.5)

    def test_reject_source_degenerate(self) -> None:
        mesh = fixture()
        mesh.vertices[1] = mesh.vertices[0]
        with self.assertRaisesRegex(ValueError, 'degenerate'):
            geometry.refine_mesh(mesh, [bmd.IDENTITY], 20)

    def test_rigid_palette_checks_and_effect_mesh_lock(self) -> None:
        def track(points):
            return memoryview(b''.join(bmd.VEC3.pack(*p) for p in points))

        positions = track([(0.0, 0.0, 0.0), (5.0, -2.0, 1.0)])
        rotations = track([(0.0, 0.0, 0.0), (0.9, -math.pi / 3, 1.4)])
        model = bmd.Model(
            10,
            b'geometry_math_fixture',
            [fixture()],
            (bmd.Action(2, False, memoryview(b'')),),
            (bmd.Bone(False, -1, b'root', (bmd.Track(positions, rotations),)),),
            memoryview(b''),
        )
        result, report = geometry.remaster_model(model)
        self.assertEqual(report['animation_keys_verified'], 2)
        self.assertGreater(report['max_world_delta_bound'], 0.0)
        self.assertEqual(len(result.meshes[0].faces), 4)
        locked, report = geometry.remaster_model(model, preserve_meshes={0})
        self.assertEqual(locked.meshes[0], model.meshes[0])
        self.assertTrue(report['meshes'][0]['procedural_mesh_locked'])
        with self.assertRaisesRegex(ValueError, 'external skeleton'):
            geometry.remaster_model(model, require_skeleton=True)
        _, report = geometry.remaster_model(model, model, require_skeleton=True)
        self.assertTrue(report['external_skeleton'])


if __name__ == '__main__':
    unittest.main(argv=['test_geometry.py'])
