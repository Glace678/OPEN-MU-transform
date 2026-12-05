"""No licenced test images: all UV shapes and pixel rasters are synthetic."""

from pathlib import Path
import tempfile
import csv
import contextlib
import io
import json
import sys
import unittest

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "overhaul"))
import bake
import retouch
import textures
import uv


class ArtContracts(unittest.TestCase):
    def test_uv_padding_and_internal_cuts(self) -> None:
        r = uv.UvRecord(
            faces=[((0.0, 0.0), (0.8, 0.0), (0.8, 1.0), (0.0, 1.0))], borders={((0.5, 0.0), (0.5, 1.0))}
        )
        a = uv.mask(r, (24, 32))
        self.assertTrue(a[15, 7])
        self.assertFalse(a[15, 16])
        self.assertTrue(a[15, 22])
        self.assertEqual(uv.pot((24, 32)), (32, 32))

    def test_sampled_local_alignment_retains_color_and_mask(self) -> None:
        n = 64
        y, x = np.indices((n, n))
        l = (128 + 35 * np.sin(x * 0.83 + y * 0.38) + 24 * np.cos(x * 0.12 + y * 0.93)).astype(np.uint8)
        rgb = np.stack((l + 11, l, l - 12), axis=-1)
        source = Image.fromarray(rgb)
        base = source.resize((256, 256), Image.Resampling.BILINEAR)
        candidate = np.asarray(base).copy()
        sy, sx = np.indices((256, 256))
        fine = ((sx % 5 - 2) * (sy % 7 - 3)).astype(np.int16)
        candidate = np.clip(candidate.astype(np.int16) + fine[:, :, None], 0, 255).astype(np.uint8)
        candidate = np.roll(candidate, 4, axis=1)
        region = np.ones((64, 64), bool)
        region[20:29, 5:17] = False
        out, evidence = retouch.merge(source, base, Image.fromarray(candidate), region, 4)
        old = np.asarray(base, dtype=np.int16)
        new = np.asarray(out, dtype=np.int16)
        self.assertGreater(evidence["registered_tiles"], 0)
        self.assertNotEqual(int(np.abs(old - new).sum()), 0)
        self.assertTrue(np.array_equal(old[80:116, 20:68], new[80:116, 20:68]))
        self.assertTrue(np.array_equal(old[:, :, 0] - old[:, :, 2], new[:, :, 0] - new[:, :, 2]))
        self.assertLess(float(np.abs((new - old).reshape(64, 4, 64, 4, 3).mean((1, 3))).mean()), 0.15)
        with self.assertRaisesRegex(ValueError, "locally registerable"):
            retouch.merge(source, base, Image.new("RGB", (256, 256), (225, 24, 15)), region, 4)
        with self.assertRaisesRegex(ValueError, "aspect"):
            retouch.merge(source, base, Image.new("RGB", (256, 400)), region, 4)

    def test_periodic_blend_and_decoder_guard(self) -> None:
        pixels = np.random.default_rng(149).integers(0, 256, (128, 128, 3), dtype=np.uint8)
        p = retouch.periodic(Image.fromarray(pixels))
        self.assertEqual(retouch.seam_error(p), (0, 0))
        self.assertTrue(np.array_equal(pixels[64, 64], np.asarray(p)[64, 64]))
        try:
            retouch._turbo()
        except ValueError:
            self.skipTest("libturbojpeg not installed")
        payload, out, evidence = retouch.encode(p, bytes(24), ".ozj", tile=True)
        self.assertEqual((evidence["tile_c0"], evidence["tile_c1"]), (0, 0))
        self.assertEqual(retouch.seam_error(textures._decode(payload, ".ozj")), (0, 0))
        self.assertEqual(retouch.seam_error(out), (0, 0))

    def test_additive_black_checked_after_two_decoders(self) -> None:
        try:
            retouch._turbo()
        except ValueError:
            self.skipTest("libturbojpeg not installed")
        native = np.zeros((32, 32, 3), dtype=np.uint8)
        native[8:24, 8:24] = [245, 71, 16]
        source = Image.fromarray(native)
        hd = source.resize((128, 128), Image.Resampling.NEAREST)
        mask = retouch.black_mask(source, 4)
        payload, pix, report = retouch.encode(hd, bytes(24), ".ozj", black=mask)
        self.assertEqual(report["additive_black_peak"], 0)
        self.assertEqual(report["additive_black_pixels"], 128 * 128 - 64 * 64)
        self.assertEqual(int(retouch.native_read_jpeg(payload, (128, 128))[mask].max()), 0)
        self.assertEqual(int(pix[mask].max()), 0)
        self.assertEqual(int(pix[64, 64, 0]), 245)

    def test_alpha_decontamination_keeps_alpha_and_opaque_rgb(self) -> None:
        raw = np.full((32, 32, 4), [22, 33, 39, 255], dtype=np.uint8)
        raw[:, 15:17] = [160, 169, 175, 96]
        raw[:, 17:] = [255, 255, 255, 0]
        im, count = retouch.matte(Image.fromarray(raw), Image.fromarray(raw), 4)
        a = np.asarray(im)
        self.assertGreater(count, 0)
        self.assertTrue(np.array_equal(a[:, :, 3], raw[:, :, 3]))
        self.assertTrue(np.array_equal(a[:, :15], raw[:, :15]))
        self.assertLess(a[15, 15, 0], raw[15, 15, 0])

    def test_cli_writes_status_and_source_bound_csv(self) -> None:
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            data = root / "Data"
            domain = data / "Interface"
            domain.mkdir(parents=True)
            ozt = bytearray(22)
            ozt[6] = 2
            ozt[16] = ozt[18] = 8
            ozt[20] = 32
            ozt[21] = 8
            ozt += bytes([48, 73, 173, 255]) * 64
            (domain / "panel.OZT").write_bytes(bytes(ozt))
            plan = root / "plan.json"
            plan.write_text(json.dumps({"panel": {"path": "Interface/panel.OZT"}}))
            with contextlib.redirect_stdout(io.StringIO()):
                status = bake.main(
                    [
                        "--data",
                        str(data),
                        "--plan",
                        str(plan),
                        "--references",
                        str(root / "refs"),
                        "--output",
                        str(root / "baked"),
                        "--evidence",
                        str(root / "evidence"),
                        "--baseline",
                    ]
                )
            self.assertEqual(status, 0)
            payload = (root / "baked/Interface/panel.OZT").read_bytes()
            self.assertEqual(textures._decode(payload, ".ozt").size, (32, 32))
            self.assertEqual((domain / "panel.OZT").read_bytes(), bytes(ozt))
            with (root / "evidence/textures.csv").open(newline="") as f:
                (row,) = list(csv.DictReader(f))
            self.assertEqual(row["status"], "baked")
            self.assertEqual(row["method"], "deterministic")
            self.assertEqual(row["source_sha256"], bake._sha(ozt))
            self.assertEqual(row["output_sha256"], bake._sha(payload))
            self.assertEqual(json.loads((root / "evidence/texture-summary.json").read_text())["imagegen_baked"], 0)

    def test_source_path_and_v2_dimension_contract(self) -> None:
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            self.assertEqual(bake._allowed(root, "Object99/x.ozj", create=True), root / "Object99/x.ozj")
            for bad in (
                "World100/x.ozj",
                "World01/x.ozj",
                "Player/../Item/b.ozj",
                "NPC\\t.ozj",
                "Npc/./a.OZT",
                "Item/x.ozj:stream",
                "/Item/x.OZJ",
            ):
                with self.subTest(bad=bad), self.assertRaises(ValueError):
                    bake._allowed(root, bad, create=True)
            self.assertEqual(bake._scale_for((28, 63), 8, 256), 4)
            with self.assertRaisesRegex(ValueError, "already too large"):
                bake._scale_for((300, 400), 4, 512)

    def test_square_reference_projection_requires_explicit_provenance(self) -> None:
        source = Image.new("RGB", (60, 20))
        raw = Image.new("RGB", (254, 254))
        projected = bake._project_guide(source, raw, "source-squeezed-square")
        self.assertEqual(projected.size, (252, 84))
        self.assertEqual(raw.size, (254, 254))
        self.assertIs(bake._project_guide(source, raw, "source-aspect"), raw)
        with self.assertRaisesRegex(ValueError, "square canvas"):
            bake._project_guide(source, projected, "source-squeezed-square")
        with self.assertRaisesRegex(ValueError, "smaller"):
            bake._project_guide(source, Image.new("RGB", (32, 32)), "source-squeezed-square")

    def test_source_texel_reconstruction_keeps_ui_colors(self) -> None:
        src = np.empty((32, 32, 3), dtype=np.uint8)
        src[:, ::2] = (36, 80, 176)
        src[:, 1::2] = (189, 150, 50)
        image = Image.fromarray(src)
        base = image.resize((128, 128), Image.Resampling.BILINEAR)
        corrected = bake._anchor_texel_averages(image, base, 4)
        self.assertEqual(corrected.size, base.size)

        def error(im):
            u = np.asarray(im, dtype=np.float32).reshape(32, 4, 32, 4, 3).mean((1, 3))
            return abs(u - src).mean()

        self.assertLess(error(corrected), 0.2 * error(base))
        self.assertTrue(np.array_equal(np.asarray(image), src))

    def test_source_anchor_preserves_alpha_and_translucent_samples(self) -> None:
        original = np.tile(np.array([40, 130, 160, 255], dtype=np.uint8), (4, 4, 1))
        original[0, 0, 3] = 128
        native = Image.fromarray(original)
        baseline = np.tile(np.array([190, 115, 55, 255], dtype=np.uint8), (16, 16, 1))
        baseline[8, 8, 3] = 254
        actual = np.asarray(bake._anchor_texel_averages(native, Image.fromarray(baseline), 4))
        self.assertTrue(np.array_equal(actual[:, :, 3], baseline[:, :, 3]))
        self.assertTrue(np.array_equal(actual[:4, :4], baseline[:4, :4]))
        self.assertTrue(np.array_equal(actual[8:12, 8:12], baseline[8:12, 8:12]))
        self.assertFalse(np.array_equal(actual[12:, 12:], baseline[12:, 12:]))


if __name__ == "__main__":
    unittest.main()
