"""Independent contract regression tests using tiny artificial ABI fixtures."""

import dataclasses
import io
from pathlib import Path
import tempfile
import unittest

from PIL import Image

from test_bmd import wire_fixture
import bmd
import real_contract as verifier


class RealContractTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.original = Path(self.temp.name) / "source"
        self.converted = Path(self.temp.name) / "stage"
        for parent in (self.original, self.converted):
            (parent / "NPC").mkdir(parents=True)

    def write(self, parent, rel, data):
        path = parent / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def result(self, path):
        return verifier.check(self.original, self.converted, [path])

    def test_fails_without_actual_sources_and_on_case_difference(self) -> None:
        report = verifier.check(self.original, self.converted)
        self.assertFalse(report["ok"])
        self.assertTrue(any("no actual source" in message for message in report["errors"]))
        self.write(self.original, "NPC/Fixture.bmd", wire_fixture()[0])
        self.write(self.converted, "NPC/fixture.bmd", wire_fixture()[0])
        self.assertFalse(self.result("NPC/Fixture.bmd")["ok"])

    def test_independent_bmd_accepts_correct_quad_embedding(self) -> None:
        source = bmd.decode(wire_fixture(quad=True, version=0xC)[0])
        mesh = source.meshes[0]
        mesh.faces[0:1] = [bmd.Face(indices, indices, indices) for indices in ((0, 1, 2), (0, 2, 3))]
        path = "NPC/Factory.bmd"
        self.write(self.original, path, wire_fixture(quad=True, version=0xC)[0])
        self.write(self.converted, path, bmd.encode(source))
        record = self.result(path)["records"][path]
        self.assertEqual(record["status"], "passed", record)
        self.assertEqual(record["keyframes_verified"], 2)

    def test_shared_midpoint_and_t_junction(self) -> None:
        model = bmd.decode(wire_fixture(quad=True)[0])
        mesh = model.meshes[0]
        old = bmd.encode(model)
        mesh.vertices.append(bmd.Vertex(0, (0.5, 0.5, 0.0)))
        mesh.normals.append(bmd.Normal(0, (0.0, 0.0, 1.0), 4))
        mesh.uvs.append((0.5, 0.5))
        mesh.faces[:] = [bmd.Face(v, v, v) for v in ((2, 4, 1), (4, 0, 1), (0, 4, 3), (4, 2, 3))]
        path = "NPC/Fixture.bmd"
        self.write(self.original, path, old)
        self.write(self.converted, path, bmd.encode(model))
        record = self.result(path)["records"][path]
        self.assertEqual(record["status"], "passed", record)
        self.assertEqual(record["meshes"][0]["split_edges"], 1)
        mesh.faces[2:] = [bmd.Face((0, 2, 3), (0, 2, 3), (0, 2, 3))]
        self.write(self.converted, path, bmd.encode(model))
        record = self.result(path)["records"][path]
        self.assertEqual(record["status"], "error", record)
        self.assertIn("topology", record["error"])

    def test_bmd_changes_to_original_vertex_or_bone_bytes_fail(self) -> None:
        wire = wire_fixture()[0]
        source = bmd.decode(wire)
        path = "NPC/Fixture.bmd"
        self.write(self.original, path, wire)
        changed = dataclasses.replace(source, skeleton_bytes=memoryview(bytes(source.skeleton_bytes) + b"a"))
        self.write(self.converted, path, bmd.encode(changed))
        self.assertIn("bone/action", self.result(path)["records"][path]["error"])
        vertex = source.meshes[0].vertices[0]
        source.meshes[0].vertices[0] = dataclasses.replace(vertex, position=(0.1, 0.1, 0.1))
        self.write(self.converted, path, bmd.encode(source))
        self.assertIn("vertex/normal/UV", self.result(path)["records"][path]["error"])

    def test_rgb_jpeg_additive_wrapper_and_quality(self) -> None:
        def jpeg(size, color, q):
            stream = io.BytesIO()
            Image.new("RGB", size, color).save(stream, "JPEG", quality=q, subsampling=0)
            return b"physical-tiny-fixture!!!" + stream.getvalue()

        path = "NPC/Fixture.OZJ"
        self.write(self.original, path, jpeg((5, 7), (0, 0, 0), 85))
        self.write(self.converted, path, jpeg((10, 14), (0, 0, 0), 96))
        self.assertTrue(self.result(path)["ok"])
        self.write(self.converted, path, jpeg((10, 14), (0, 0, 0), 90))
        self.assertIn("quality", self.result(path)["records"][path]["error"])
        self.write(self.converted, path, jpeg((10, 14), (5, 5, 5), 96))
        self.assertFalse(self.result(path)["ok"])
