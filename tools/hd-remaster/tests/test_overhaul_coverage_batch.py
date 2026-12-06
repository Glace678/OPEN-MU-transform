"""Only synthetic inputs; a fixture never establishes real tool provenance."""
from __future__ import annotations
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest

from PIL import Image, PngImagePlugin

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "overhaul"), str(ROOT)]

import coverage_batch as batch
import coverage_queue as queue


def hash_of(v):
    return hashlib.sha256(v).hexdigest()


class CoveragePolicyTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def _make_png(self, name, *, metadata=None):
        raw = io.BytesIO()
        im = Image.new("RGBA", (32, 32), (36, 241, 128, 126))
        png_info = PngImagePlugin.PngInfo()
        if metadata:
            png_info.add_text("comment", metadata)
        im.save(raw, "PNG", pnginfo=png_info)
        p = self.root / name
        p.write_bytes(raw.getvalue())
        return p, {"sha256": hash_of(p.read_bytes()), "width": "32", "height": "32"}

    def test_raw_and_pixel_hash_have_separate_roles(self):
        p1, ref1 = self._make_png("one.png", metadata="hello")
        p2, ref2 = self._make_png("two.png", metadata="world")
        self.assertNotEqual(ref1["sha256"], ref2["sha256"])
        self.assertEqual(batch._verify_png(p1, ref1), batch._verify_png(p2, ref2))
        with self.assertRaisesRegex(ValueError, "differs"):
            batch._verify_png(p1, ref2)

    def test_reject_wrong_guide_dimensions(self):
        p, r = self._make_png("one.png")
        with self.assertRaisesRegex(ValueError, "singly-framed"):
            batch._verify_png(p, r | {"width": "1254"})

    def test_counting_gate_refuses_mislabeled_content(self):
        digest = hash_of(b"test; not a production image")
        case = dict(path="World1/TileStone.OZJ", source_sha256=digest, reference_status="accepted",
                    reference_sha256=digest, output_sha256=digest, status="baked", method="imagegen-registered")
        ref = dict(path=case["path"], status="accepted", tool_provenance=batch.PROVIDER,
                   sha256=digest, baked_output_sha256=digest)
        source = dict(path=case["path"], bytes_sha256=digest)
        batch._check_routes(case, ref, source, {})
        for method in ("deterministic", "original", "reference-registered"):
            with self.assertRaisesRegex(ValueError, "wrong production method"):
                batch._check_routes(case | {"method": method}, ref, source, {})
        with self.assertRaisesRegex(ValueError, "already verified"):
            batch._check_routes(case, ref, source, {case["path"].casefold(): source})
        with self.assertRaisesRegex(ValueError, "first-party"):
            batch._check_routes(case, ref | {"tool_provenance": "synthetic"}, source, {})

    def test_previous_base_is_not_an_unverified_small_sample(self):
        with self.assertRaisesRegex(ValueError, "7,551"):
            batch._baseline({"rows": []})
        self.assertEqual(batch.GOAL, 6796)

    @staticmethod
    def _row(index, pixels, **kwargs):
        p = f"World1/TileRock{index}.OZJ"
        return (dict(route=p.casefold(), path=p, domain="world1", width=128, height=128,
                     pixels_sha256=pixels, prior_status="unattempted", gate="source-structure-candidate",
                     bmd_users=[], literal_loadbitmap=False, dynamic_route="verified-route") | kwargs)

    def test_queue_filters_history_and_same_content_without_touching_denominator(self):
        p0 = self._row(0, "base-pixels", prior_status="prior-manifest-accepted")
        p1 = self._row(1, "base-pixels")
        p2 = self._row(2, "new-pixels")
        p3 = self._row(3, "new-pixels")
        p4 = self._row(4, "other-pixels", gate="no-registerable-source-structure")
        p5 = self._row(5, "clean-pixels", dynamic_route="")
        ledger = {"rows": [p0, p1, p2, p3, p4, p5]}
        self.assertEqual(queue.select(ledger, {"world"}, [], 4), [p2])
        self.assertEqual(queue.select(ledger, {"world"}, [], 4, by_content=False), [p1, p2, p3])
        with self.assertRaisesRegex(ValueError, "absent/ineligible"):
            queue.select(ledger, {"world"}, [], 4, exact=[p5["path"]])
        with self.assertRaisesRegex(ValueError, "no eligible"):
            queue.select(ledger, {"world"}, [{"x": {"path": p2["path"]}}], 4)


if __name__ == "__main__":
    unittest.main()
