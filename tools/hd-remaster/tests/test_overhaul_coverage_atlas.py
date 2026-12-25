"""Synthetic validation fixtures only: never evidence of an ImageGen result."""
from __future__ import annotations

import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "overhaul"), str(ROOT)]

import coverage_atlas as atlas
import overhaul_package as pack
import textures


def encode(image, kind="PNG"):
    f = io.BytesIO()
    image.save(f, format=kind)
    return f.getvalue()


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


class AtlasTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.data = Path(temp.name) / "Data"
        (self.data / "World1").mkdir(parents=True)
        self.base = {}
        self.guides = {}
        self.cells = []
        self.image = Image.new("RGB", (1120, 1120), "#ff00ff")
        shapes = ((1, 1, 20, 17), (4, 40, 51, 50), (20, 4, 60, 39), (52, 47, 63, 60))
        for i, (rect, tile) in enumerate(zip(atlas.PANELS, shapes)):
            source = Image.new("RGB", (64, 64), (18, 53, 68))
            ImageDraw.Draw(source).rectangle(tile, fill=(230, 120, 28))
            path = f"World1/TileFixture{i}.OZJ"
            original = bytes(24) + encode(source, "JPEG")
            (self.data / path).write_bytes(original)
            decoded = textures._decode(original, ".ozj")
            asset = sha(path.casefold().encode("ascii"))
            self.base[path.casefold()] = {
                "path": path, "id": asset, "bytes_sha256": sha(original), "suffix": ".ozj",
                "width": 64, "height": 64, "channels": 3, "tileable": True, "additive": False,
                "gate": "source-structure-candidate", "pixels_sha256": sha(decoded.tobytes()),
                "dynamic_route": "synthetic-fixture-route",
            }
            scaled = decoded.resize((512, 512), Image.Resampling.NEAREST)
            source.close()
            self.image.paste(scaled, rect)
            guide = encode(scaled)
            self.guides[asset] = guide
            self.cells.append({
                "id": asset, "path": path, "source_sha256": sha(original),
                "source_rect": list(rect), "crop_rect": list(rect), "crop_sha256": sha(guide),
            })
        self.raw = encode(self.image)
        self.proof = {
            "format": atlas.FORMAT, "provider": atlas.PROVIDER,
            "raw_sha256": sha(self.raw), "raw_bytes": len(self.raw),
            "raw_size": [1120, 1120], "source_atlas_sha256": sha(self.raw),
            "cells": self.cells,
        }

    def verify(self, raw=None, proof=None):
        return atlas.certify(proof or self.proof, raw or self.raw, self.data, self.base, self.guides.__getitem__)

    def changed_image(self, image):
        changed = encode(image)
        return changed, self.proof | {"raw_sha256": sha(changed), "raw_bytes": len(changed)}

    def test_complete_record_binds_each_crop_and_original(self):
        self.assertEqual(self.verify(), self.guides.keys())
        self.assertEqual(atlas.raw_member(self.proof), f"atlases/{sha(self.raw)}.png")

    def test_raw_data_cannot_be_changed_or_omitted(self):
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            self.verify(raw=self.raw + b"fixture")
        with self.assertRaisesRegex(ValueError, "without.*evidence"):
            pack.atlas_reference_inputs({}, {atlas.raw_member(self.proof): self.data / "nonexistent"})

    def test_a_swapped_panel_does_not_get_source_credit(self):
        changed = self.image.copy()
        changed.paste(self.image.crop(atlas.PANELS[1]), atlas.PANELS[0])
        with self.assertRaisesRegex(ValueError, "swapped"):
            self.verify(*self.changed_image(changed))

    def test_raw_atlas_with_changed_gutter_rejected(self):
        changed = self.image.copy()
        ImageDraw.Draw(changed).rectangle((552, 0, 561, 1119), fill=(17, 17, 25))
        with self.assertRaisesRegex(ValueError, "gutter"):
            self.verify(*self.changed_image(changed))

    def test_pasted_crop_with_another_pixel_is_not_raw_atlas(self):
        crop_id = self.cells[0]["id"]
        crop = self.image.crop(atlas.PANELS[0])
        crop.putpixel((200, 200), (1, 9, 3))
        self.guides[crop_id] = encode(crop)
        self.cells[0]["crop_sha256"] = sha(self.guides[crop_id])
        with self.assertRaisesRegex(ValueError, "not pixels"):
            self.verify()

    def test_same_original_pixels_cannot_fill_multiple_cells(self):
        self.base[self.cells[2]["path"].casefold()]["pixels_sha256"] = self.base[
            self.cells[1]["path"].casefold()]["pixels_sha256"]
        with self.assertRaisesRegex(ValueError, "same original"):
            self.verify()

    def test_structurally_valid_but_unused_stock_is_not_eligible(self):
        self.base[self.cells[0]["path"].casefold()]["dynamic_route"] = ""
        with self.assertRaisesRegex(ValueError, "not a certified opaque atlas tile"):
            self.verify()

    def test_unproved_route_and_wrong_geometry_do_not_qualify(self):
        self.cells[1]["crop_rect"][0] += 1
        with self.assertRaisesRegex(ValueError, "geometry"):
            self.verify()
        self.base[self.cells[1]["path"].casefold()]["additive"] = True
        with self.assertRaisesRegex(ValueError, "not a certified opaque atlas tile"):
            self.verify()


if __name__ == "__main__":
    unittest.main()
