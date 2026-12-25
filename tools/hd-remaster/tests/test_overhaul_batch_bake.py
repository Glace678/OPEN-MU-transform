"""Content-bound UV index contracts without proprietary fixtures."""
from contextlib import closing
from pathlib import Path
import json
import os
import sqlite3
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "overhaul"))
import bake
import uv


class UvIndexTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.data = self.root / "Data"
        for group in ("Player", "NPC"):
            (self.data / group).mkdir(parents=True)
        self.model = self.data / "Player" / "Body.bmd"
        self.model.write_bytes(b"original bmd data")
        self.route = "player/body.ozj"
        self.empty = "npc/unused.ozt"
        (self.data / "Player" / "body.OZJ").write_bytes(b"texture bytes are not geometry")
        (self.data / "NPC" / "unused.OZT").write_bytes(b"unused texture")
        self.cache = self.root / "uv.sqlite"
        self.record = uv.UvRecord(
            faces=[((0., 0.), (1., 0.), (0., 1.))],
            borders={((0., 0.), (1., 0.))},
            users={"Player/Body.bmd"}, needs_repeat_review=True, uncertain=False,
        )

    def _build(self):
        with patch.object(uv, "collect", return_value=({self.route: self.record}, {"models_seen": 1})) as collector:
            result, diagnostics = bake._collect_cached_uv(self.data, {self.route}, self.cache)
        collector.assert_called_once_with(self.data, {self.route, self.empty})
        self.assertEqual(result, {self.route: self.record})
        self.assertEqual(diagnostics["uv_cache_mode"], "built")

    def test_restore_disjoint_batch_without_reparsing(self):
        self._build()
        with patch.object(uv, "collect", side_effect=AssertionError("reparsed BMD")):
            actual, detail = bake._collect_cached_uv(self.data, {self.route}, self.cache)
            empty, _ = bake._collect_cached_uv(self.data, {self.empty}, self.cache)
        self.assertEqual(actual, {self.route: self.record})
        self.assertEqual(empty, {})
        self.assertEqual(detail["uv_cache_mode"], "reused")

    def test_same_size_and_mtime_model_change_fails_until_explicit_rebuild(self):
        self._build()
        prior = self.model.stat()
        self.model.write_bytes(b"modified bmd data")
        os.utime(self.model, ns=(prior.st_atime_ns, prior.st_mtime_ns))
        self.assertEqual(self.model.stat().st_size, prior.st_size)
        with self.assertRaisesRegex(ValueError, "source identity mismatch"):
            bake._collect_cached_uv(self.data, {self.route}, self.cache)
        with patch.object(uv, "collect", return_value=({}, {"models_seen": 1})):
            result, diagnostics = bake._collect_cached_uv(self.data, {self.route}, self.cache, rebuild=True)
        self.assertEqual(result, {})
        self.assertEqual(diagnostics["uv_cache_mode"], "built")

    def test_new_route_and_corrupt_record_fail_closed(self):
        self._build()
        with closing(sqlite3.connect(self.cache)) as conn:
            with conn:
                conn.execute("update routes set payload=? where route=?", (b"null", self.route))
        with self.assertRaisesRegex(ValueError, "checksum differs"):
            bake._collect_cached_uv(self.data, {self.route}, self.cache)
        (self.data / "NPC" / "fresh.ozt").write_bytes(b"new namespace")
        with self.assertRaisesRegex(ValueError, "source identity mismatch"):
            bake._collect_cached_uv(self.data, {self.route}, self.cache)

    def test_texture_replacement_does_not_invalidate_geometry_index(self):
        self._build()
        (self.data / "Player" / "body.OZJ").write_bytes(b"other rgba")
        with patch.object(uv, "collect", side_effect=AssertionError("reparsed BMD")):
            result, _ = bake._collect_cached_uv(self.data, {self.route}, self.cache)
        self.assertEqual(result, {self.route: self.record})

    def test_model_change_during_index_build_does_not_publish(self):
        def writer(*unused):
            self.model.write_bytes(b"changed mid-build")
            return {}, {}
        with patch.object(uv, "collect", side_effect=writer):
            with self.assertRaisesRegex(ValueError, "changed during"):
                bake._collect_cached_uv(self.data, {self.route}, self.cache)
        self.assertFalse(self.cache.exists())

    def test_cli_inventory_build_and_reuse(self):
        plan = self.root / "plan.json"
        plan.write_text(json.dumps({"body": {"path": "Player/body.OZJ"}}))
        args = ["--data", str(self.data), "--plan", str(plan), "--references", str(self.root / "refs"),
                "--output", str(self.root / "baked"), "--evidence", str(self.root / "evidence"),
                "--inventory-only", "--uv-cache", str(self.cache)]
        with patch.object(uv, "collect", return_value=({self.route: self.record}, {"models_seen": 1})):
            self.assertEqual(bake.main(args), 0)
        with patch.object(uv, "collect", side_effect=AssertionError("reparsed BMD")):
            self.assertEqual(bake.main(args), 0)
        evidence = json.loads((self.root / "evidence" / "uv-coverage.json").read_text())
        self.assertEqual(evidence["statistics"]["uv_cache_mode"], "reused")
        self.assertEqual(evidence["routes"][self.route]["models"], ["Player/Body.bmd"])


if __name__ == "__main__":
    unittest.main()
