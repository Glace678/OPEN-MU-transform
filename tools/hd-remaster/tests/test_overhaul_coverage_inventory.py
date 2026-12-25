"""Exercise original inventory guards with synthetic fixtures only."""
import csv
import json
from pathlib import Path
import tempfile
import unittest

import numpy as np
from PIL import Image

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "overhaul"))
import coverage_inventory as coverage


class CoverageInventoryTest(unittest.TestCase):
    def test_single_denominator_and_duplicate_case(self):
        with tempfile.TemporaryDirectory() as root:
            data = Path(root)
            for name in ("World99/X.ozj", "World100/Y.ozt", "Effects/Z.ozj", "Logo/A.ozt"):
                path = data / name
                path.parent.mkdir(exist_ok=True)
                path.write_bytes(b"fixture")
            self.assertEqual(set(coverage.canonical_paths(data)), {"world99/x.ozj", "logo/a.ozt"})
            collision = data / "Logo/a.OZT"
            if collision.exists():
                self.skipTest("case-insensitive filesystem")
            collision.touch()
            with self.assertRaisesRegex(ValueError, "casefold collision"):
                coverage.canonical_paths(data)

    def test_route_evidence_is_not_folder_guess(self):
        self.assertEqual(coverage.dynamic_route("world7/exttile16.ozj"), "world-mapmanager-tile-call-family")
        self.assertEqual(coverage.dynamic_route("world7/exttile17.ozj"), "")
        self.assertEqual(coverage.dynamic_route("world7/tilegrass02.ozt"), "world-mapmanager-tile-call-family")
        self.assertEqual(coverage.dynamic_route("world7/mini_map.ozt"), "world-minimap-fixed-rectangle")
        self.assertEqual(coverage.dynamic_route("world7/terrainlight.ozj"), "world-cpu-terrain-light-special-loader")
        self.assertEqual(coverage.dynamic_route("world7/rain01.ozt"), "")
        self.assertEqual(coverage.dynamic_route("world1/rain01.ozt"), "world-mapmanager-weather-call-family")

    def test_registration_enforces_texture_energy_and_visible_holdout(self):
        checker = np.indices((32, 32)).sum(axis=0) % 2
        source = Image.fromarray((checker * 240).astype(np.uint8)).convert("RGB")
        visible = np.ones((32, 32), dtype=bool)
        self.assertTrue(coverage.registration_possible(source, visible))
        self.assertFalse(coverage.registration_possible(Image.new("RGB", (32, 32)), visible))
        self.assertFalse(coverage.registration_possible(source, visible & (checker < 0)))

    def test_resume_snapshot_is_immutable(self):
        rows = [{"id": "P", "bytes_sha256": "s1"}]
        prev = {"format": coverage.FORMAT, "rows": rows}
        coverage.reconcile_previous(prev, rows)
        with self.assertRaisesRegex(ValueError, "original source snapshot changed"):
            coverage.reconcile_previous(prev, [{"id": "P", "bytes_sha256": "s2"}])

    def test_package_manifest_rejects_case_collision(self):
        sha = "a" * 64
        entry = {"path": "reference/A.png", "sha256": sha}
        entries = [entry, {"path": "reference/a.png", "sha256": sha}]
        volume = {"file": "one.zip", "kind": "references", "sha256": sha, "bytes": 123, "entries": entries}
        with self.assertRaisesRegex(ValueError, "duplicate package entry"):
            coverage.package_entries({"packages": [volume]})


    def test_accepted_requires_authentic_manifest_links(self):
        with tempfile.TemporaryDirectory() as root:
            directory = Path(root)
            key = "Player/touch.OZJ"
            source, output, ref, record = (chr(97 + i) * 64 for i in range(4))
            image = {"path": "references/touch.png", "sha256": ref}
            overlay = {"path": "Data/HDCache/Rebuilt-v2/player/touch.ozj.mhd", "sha256": record}
            parts = [{"file": f"{kind}.zip", "kind": kind, "bytes": 100, "sha256": source, "entries": [entry]}
                     for kind, entry in (("install", overlay), ("references", image))]
            (directory / "packages.json").write_text(json.dumps({"packages": parts}))
            rows = {
                "textures.csv": {"path": key, "status": "baked", "method": "imagegen-registered",
                                 "output_sha256": output, "reference_sha256": ref, "source_sha256": source},
                "art-references.csv": {"path": key, "status": "accepted", "tool_provenance": "OpenAI built-in ImageGen",
                                       "sha256": ref, "baked_output_sha256": output, "file_name": "touch.png"},
            }
            for name, row in rows.items():
                with (directory / name).open("w", newline="") as stream:
                    writer = csv.DictWriter(stream, row.keys())
                    writer.writeheader()
                    writer.writerow(row)
            accepted = coverage.read_provenance(directory)
            self.assertEqual(accepted[key.casefold()][1]["sha256"], ref)
            image["sha256"] = source
            (directory / "packages.json").write_text(json.dumps({"packages": parts}))
            with self.assertRaisesRegex(ValueError, "inconsistent ImageGen manifests"):
                coverage.read_provenance(directory)


if __name__ == "__main__":
    unittest.main()
