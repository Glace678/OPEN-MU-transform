"""Byte-level contract fixtures only; these are not MU client assets."""

import io
from pathlib import Path
import struct
import tempfile
import unittest

import numpy as np
from PIL import Image
from PIL.JpegImagePlugin import get_sampling

import textures


class TexturesTest(unittest.TestCase):
    def setUp(self) -> None:
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)

    def put(self, suffix, data):
        path = self.root / ("source" + suffix)
        path.write_bytes(data)
        return path, self.root / ("output" + suffix)

    @staticmethod
    def ozt(pixels, descriptor=8, kind=2):
        h, w, _ = pixels.shape
        return (
            b"ABCD"
            + struct.pack("<BBBHHBHHHHBB", 0, 0, kind, 0, 0, 0, 0, 0, w, h, 32, descriptor)
            + pixels[::-1, :, [2, 1, 0, 3]].tobytes()
        )

    @staticmethod
    def ozj(pixels):
        blob = io.BytesIO()
        Image.fromarray(pixels).save(blob, "JPEG", quality=90, subsampling=0)
        return b"1234567890abcdefghijklmn" + blob.getvalue()

    def test_ozt_orientation_channels_and_alpha_bleed(self) -> None:
        original = np.zeros((7, 11, 4), dtype=np.uint8)
        original[:, :, :3] = 255
        original[0:3, 2:7] = (201, 4, 22, 255)
        original[4:7, 2:7] = (6, 12, 223, 255)
        data = self.ozt(original)
        src, dst = self.put(".OZT", data)
        np.testing.assert_array_equal(np.asarray(textures.decode(src)), original)
        result = textures.remaster(src, dst)
        self.assertEqual(result["new_size"], [44, 28])
        self.assertEqual(result["gpu_size"], [64, 32])
        self.assertEqual(result["components"], 4)
        self.assertEqual(src.read_bytes(), data)
        pixels = np.asarray(textures.decode(dst))
        self.assertEqual(tuple(pixels[0, 14]), (201, 4, 22, 255))
        self.assertEqual(tuple(pixels[-1, 14]), (6, 12, 223, 255))
        self.assertEqual(tuple(pixels[0, 5]), (201, 4, 22, 0))
        self.assertEqual(tuple(pixels[-1, 5]), (6, 12, 223, 0))
        raw = dst.read_bytes()
        self.assertEqual(raw[:4], b"ABCD")
        self.assertEqual(raw[6], 2)
        self.assertEqual(raw[20:22], b"\x20\x08")
        self.assertEqual(raw[22 + 14 * 4 : 26 + 14 * 4], b"\xdf\x0c\x06\xff")
        self.assertEqual(len(raw), 22 + 44 * 28 * 4)

    def test_ozj_black_core_and_color_sampling_are_decoded_checks(self) -> None:
        original = np.zeros((33, 61, 3), dtype=np.uint8)
        original[11:21, 24:37] = (204, 75, 24)
        data = self.ozj(original)
        src, dst = self.put(".OZJ", data)
        result = textures.remaster(src, dst)
        self.assertEqual(result["new_size"], [244, 132])
        self.assertEqual(result["gpu_size"], [256, 256])
        self.assertEqual(result["components"], 3)
        self.assertLessEqual(result["black_core_peak"], 4)
        pixels = np.asarray(textures.decode(dst))
        self.assertTrue(np.all(pixels[:8, :8] == 0))
        np.testing.assert_allclose(pixels[65, 122], original[16, 30], atol=2)
        output = dst.read_bytes()
        self.assertEqual(output[:24], data[:24])
        with Image.open(io.BytesIO(output[24:])) as jpg:
            self.assertEqual(get_sampling(jpg), 0)
            self.assertLessEqual(max(jpg.quantization[0]), 10)
        textures.remaster(src, dst)
        self.assertEqual(output, dst.read_bytes())

    def test_deblock_reduces_small_block_blend_keeps_true_edges(self) -> None:
        line = np.concatenate([np.full(8, 100), np.full(8, 109), np.full(8, 215)])
        field = np.repeat(line.reshape(1, 24, 1), 3, axis=2).astype(np.uint8)
        got = textures._deblock(field, 2)
        self.assertLess(got[0, 8, 0] - got[0, 7, 0], 9)
        self.assertEqual(got[0, 15, 0], 109)
        self.assertEqual(got[0, 16, 0], 215)
        self.assertEqual(field[0, 8, 0], 109)

    def test_ozt_legacy_header_manifests_and_output_guard(self) -> None:
        data = self.ozt(np.zeros((3, 5, 4), dtype=np.uint8), descriptor=0, kind=0)
        src, dst = self.put(".OZT", data)
        self.assertEqual(textures.validate(src)["size"], [5, 3])
        textures.remaster(src, dst)
        self.assertEqual(dst.read_bytes()[6], 2)
        with self.assertRaises(textures.TextureError):
            textures.remaster(src, src)
        with self.assertRaises(textures.TextureError):
            textures.remaster(src, dst.with_suffix(".OZJ"))

    def test_invalid_native_containers_do_not_write(self) -> None:
        rgba = np.zeros((3, 5, 4), dtype=np.uint8)
        invalid = (
            self.ozt(rgba, descriptor=0x28),
            self.ozt(rgba, kind=10),
            self.ozt(rgba)[:-1],
            self.ozt(rgba) + b"x",
        )
        for sample in invalid:
            src, dst = self.put(".OZT", sample)
            dst.write_bytes(b"existing")
            with self.assertRaises(textures.TextureError):
                textures.remaster(src, dst)
            self.assertEqual(dst.read_bytes(), b"existing")
        src, dst = self.put(".OZJ", b"0" * 25)
        with self.assertRaises(textures.TextureError):
            textures.remaster(src, dst)

    def test_runtime_budget_doubling_reduction_preserves_uv_padding(self) -> None:
        for old, expected in (((257, 17), (514, 34)), ((1023, 1), (1023, 1)), ((127, 51), (508, 204))):
            with self.subTest(old=old):
                self.assertEqual(textures._target(old, 4, 1024), expected)
                for before, after in zip(old, expected):
                    self.assertEqual(before / textures._pot(before), after / textures._pot(after))
        with self.assertRaises(textures.TextureError):
            textures._target((1025, 12), 4, 1024)
        original = np.zeros((1, 1023, 4), dtype=np.uint8)
        src, dst = self.put(".OZT", self.ozt(original))
        record = textures.remaster(src, dst, max_size=1024)
        self.assertFalse(record["changed"])
        self.assertEqual(src.read_bytes(), dst.read_bytes())


if __name__ == "__main__":
    unittest.main()
