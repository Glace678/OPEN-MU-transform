"""Host-side checks for selection/path contracts; no game assets are fabricated."""

import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))
import compare


class ComparisonTests(unittest.TestCase):
    def test_baseline_has_required_representatives(self) -> None:
        samples = compare.validate_manifest(compare.default_manifest())
        self.assertEqual(len(samples), 12)
        self.assertIn("Monster/Monster19.bmd", [s.get("model") for s in samples if s.get("boss")])
        self.assertTrue(all(s["skeleton"] == "Player/Player.bmd" for s in samples if s["kind"] == "player"))

    def test_invalid_manifest(self) -> None:
        original = compare.default_manifest()
        for amend in (
            lambda s: s.pop(0) and s.pop(0),  # no male sets
            lambda s: s.pop(4),  # only two NPCs
            lambda s: s.pop(),  # only four monsters
            lambda s: s[0]["parts"].pop("armor"),
            lambda s: s[-1].update(model=s[-2]["model"]),
            lambda s: s[-1].update(model="Monster/../NPC/Fake.bmd"),
            lambda s: s[-1].update(motion=[True, 1]),
            lambda s: s[-1].update(id="../evil"),
        ):
            with self.subTest(amend=amend):
                manifest = copy.deepcopy(original)
                amend(manifest["samples"])
                with self.assertRaises(ValueError):
                    compare.validate_manifest(manifest)

    def test_additive_preview_opt_in_uses_part_and_explicit_slot(self) -> None:
        defaults = compare.default_manifest()
        self.assertTrue(all("additive_meshes" not in sample for sample in defaults["samples"]))
        defaults["samples"][0]["additive_meshes"] = {"helm": [0], "boot": [1, 2]}
        defaults["samples"][-1]["additive_meshes"] = {"model": [1]}
        self.assertEqual(compare.validate_manifest(defaults)[-1]["additive_meshes"], {"model": [1]})
        for invalid in (
            True,
            [1],
            {"model": [False]},
            {"model": [0, 0]},
            {"model": []},
            {"model": [-1]},
            {"model": [50]},
            {"head": [0]},
        ):
            with self.subTest(invalid=invalid):
                defaults["samples"][-1]["additive_meshes"] = invalid
                with self.assertRaisesRegex(ValueError, "additive"):
                    compare.validate_manifest(defaults)

    def test_paths_are_case_insensitive_but_cannot_escape(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            outer = Path(td)
            root = outer / "Data"
            npc = root / "Npc"
            npc.mkdir(parents=True)
            file = npc / "Smith01.BMD"
            file.touch()
            self.assertEqual(compare.resolve_path(root, "NPC/smith01.bmd"), file)
            (npc / "smith01.bmd").touch()
            if len(list(npc.iterdir())) > 1:
                with self.assertRaises(ValueError):
                    compare.resolve_path(root, "NPC/Smith01.bmd")
            try:
                (npc / "escape").symlink_to(outer, target_is_directory=True)
            except OSError:
                pass
            else:
                with self.assertRaises(ValueError):
                    compare.resolve_path(root, "NPC/escape")

    def test_default_cli_emits_editable_manifest_without_blender(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            target = Path(td) / "manifest.json"
            subprocess.run(
                [sys.executable, str(HERE / "compare.py"), "--write-default-manifest", str(target)], check=True
            )
            self.assertEqual(json.loads(target.read_text()), compare.default_manifest())


if __name__ == "__main__":
    unittest.main()
