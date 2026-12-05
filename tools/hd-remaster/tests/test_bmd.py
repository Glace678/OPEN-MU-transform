"""Hand-packed wire fixtures; none of these are game assets."""

from __future__ import annotations

import dataclasses
import math
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import bmd


def field(value: bytes) -> bytes:
    return value.ljust(32, b"\0")


def wire_fixture(*, version: int = 0xA, quad: bool = False, external: bool = False) -> tuple[bytes, bytes]:
    nm, nb, na = 1, (0 if external else 3), (0 if external else 1)
    plain = struct.pack("<32s3h", field(b"abi_fixture.smd"), nm, nb, na)
    vertices = [(0, (0.0, 0.0, 0.0)), (0, (1.0, 0.0, 0.0)), (0, (0.0, 1.0, 0.0))]
    if quad:
        vertices.insert(2, (0, (1.0, 1.0, 0.0)))
    if external:
        vertices[1] = (2, (1.0, 0.0, 0.0))
    count = len(vertices)
    plain += struct.pack("<5h", count, count, count, 1, 0)
    plain += b"".join(struct.pack("<h2s3f", node, b"V!", *p) for node, p in vertices)
    plain += b"".join(
        struct.pack("<h2s3fh2s", node, b"N!", 0.0, 0.0, 1.0, n, b"!!") for n, (node, _) in enumerate(vertices)
    )
    plain += b"".join(struct.pack("<2f", p[0], p[1]) for _, p in vertices)
    slots = tuple(range(count)) if quad else (0, 1, 2, -987)
    plain += bytes((count, 0xFE)) + struct.pack("<12h", *(slots * 3)) + bytes(range(38))
    plain += field(b"fixture_texture.jpg")
    suffix = bytearray()
    if not external:
        # Locked root positions; byte 127 is a valid nonzero on-disk flag.
        suffix.extend(struct.pack("<hB6f", 2, 127, *range(6)))
        suffix.extend(
            struct.pack(
                "<B32sh6f6f",
                0,
                field(b"root"),
                -1,
                10.0,
                20.0,
                30.0,
                60.0,
                70.0,
                40.0,
                0.0,
                0.0,
                0.0,
                0.0,
                0.0,
                math.pi / 2,
            )
        )
        suffix.extend(struct.pack("<B32sh6f6f", 0, field(b"child"), 0, 2.0, 0.0, 0.0, 2.0, 0.0, 0.0, *([0.0] * 6)))
        suffix.extend(b"\xee")  # Dummy slot, with no name/parent/tracks
    suffix.extend(b"ignored inner tail\0")
    plain += suffix
    if version == 0xA:
        return b"BMD\x0a" + plain, bytes(suffix)
    return b"BMD\x0c" + struct.pack("<i", len(plain)) + bmd._crypt(plain, True) + b"outer tail", bytes(suffix)


class BMDWireTests(unittest.TestCase):
    def test_known_map_vectors(self) -> None:
        # Known recurrence from ZzzLodTerrain.h: e.g. rolling after byte 0x8F is 0xCC.
        clear = b"\x00\x01\xff\x00"
        encrypted = bytes.fromhex("8fbe a813")
        self.assertEqual(bmd._crypt(clear, True), encrypted)
        self.assertEqual(bmd._crypt(encrypted, False), clear)

    def test_exact_round_trip_and_mesh_only_edit(self) -> None:
        for version in (0xA, 0xC):
            with self.subTest(version=version):
                data, tail = wire_fixture(version=version)
                model = bmd.decode(data)
                self.assertEqual(bytes(model.skeleton_bytes), tail)
                self.assertEqual(model.meshes[0].texture_name, field(b"fixture_texture.jpg"))
                self.assertEqual(bmd.encode(model), data)
                mesh = model.meshes[0]
                mesh.vertices[0] = dataclasses.replace(mesh.vertices[0], position=(0.125, 0, 0))
                rebuilt = bmd.decode(bmd.encode(model))
                self.assertEqual(bytes(rebuilt.skeleton_bytes), tail)
                self.assertEqual(rebuilt.meshes[0].vertices[0].position, (0.125, 0.0, 0.0))
                self.assertEqual(rebuilt.meshes[0].faces[0].raw, mesh.faces[0].raw)
                bmd.validate_output(rebuilt)

    def test_pose_chain_with_lock_and_dummy(self) -> None:
        model = bmd.decode(wire_fixture()[0])
        palette = bmd.pose(model, 0, 1)
        point = bmd.transform_point(palette[1], (1, 0, 0))
        for got, expected in zip(point, (10, 23, 40)):
            self.assertAlmostEqual(got, expected, places=6)
        for got, expected in zip(bmd.inverse_point(palette[1], point), (1, 0, 0)):
            self.assertAlmostEqual(got, expected, places=6)
        v = bmd.transform_normal(palette[1], (0, 1, 0))
        for got, expected in zip(v, (-1, 0, 0)):
            self.assertAlmostEqual(got, expected, places=6)
        self.assertEqual(palette[2], bmd.IDENTITY)
        self.assertEqual(len(palette), bmd.MAX_BONES)
        with self.assertRaisesRegex(bmd.BMDError, "pose frame"):
            bmd.pose(model, 0, 2)

    def test_external_player_palette_and_quads(self) -> None:
        armor = bmd.decode(wire_fixture(external=True)[0])
        self.assertEqual(armor.meshes[0].vertices[1].node, 2)
        quad = bmd.decode(wire_fixture(quad=True)[0])
        self.assertEqual(quad.meshes[0].faces[0].polygon, 4)
        bmd.pose(armor, 0, 1, skeleton=quad)
        with self.assertRaisesRegex(bmd.BMDError, "triangles only"):
            bmd.validate_output(quad)

    def test_invalid_mesh_texture_normal_bind_or_face_uv(self) -> None:
        cases = (
            (4 + 38 + 8, "<h", 1, "material slot"),
            (4 + 38 + 10, "<h", 200, "vertex bone"),
            (4 + 38 + 10 + 4, "<f", math.nan, "finite"),
            (4 + 38 + 10 + 3 * 16 + 16, "<h", 3, "BindVertex"),
            (4 + 38 + 10 + 3 * (16 + 20 + 8) + 18, "<h", 3, "face UV"),
        )
        for offset, fmt, val, diagnostic in cases:
            bad = bytearray(wire_fixture()[0])
            struct.pack_into(fmt, bad, offset, val)
            with self.subTest(diagnostic=diagnostic), self.assertRaisesRegex(bmd.BMDError, diagnostic):
                bmd.decode(bytes(bad))

    def test_rejects_truncated_core_and_invalid_encrypted_size(self) -> None:
        data = wire_fixture()[0]
        for cut in (0, 4, 35, 40, 80, 180, 260, len(data) - len(b"ignored inner tail\0") - 1):
            with self.subTest(cut=cut), self.assertRaises(bmd.BMDError):
                bmd.decode(data[:cut])
        for size in (0, -1, 100_000):
            raw = bytearray(wire_fixture(version=0xC)[0])
            struct.pack_into("<i", raw, 4, size)
            with self.subTest(size=size), self.assertRaisesRegex(bmd.BMDError, "encrypted length"):
                bmd.decode(bytes(raw))

    def test_zero_area_detected_at_pose_validation(self) -> None:
        model = bmd.decode(wire_fixture()[0])
        mesh = model.meshes[0]
        mesh.faces[0] = dataclasses.replace(mesh.faces[0], vertices=(0, 0, 2))
        with self.assertRaisesRegex(bmd.BMDError, "zero area"):
            bmd.validate_output(model)


if __name__ == "__main__":
    unittest.main()
