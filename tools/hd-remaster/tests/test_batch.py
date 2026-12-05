"""Coordinator safety: test filenames/bytes are formats or inert markers, not game assets."""

import os
from pathlib import Path
import tempfile
import unittest
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import remaster


class StagingTest(unittest.TestCase):
    def fill(self, parent):
        source = parent / "Data"
        for name in ("Player", "monster", "NPC"):
            directory = source / name
            (directory / "Empty").mkdir(parents=True)
            (directory / "mesh.BmD").write_bytes(b"inventory marker only")
            (directory / "image.OzT").write_bytes(b"inventory marker only")
            (directory / "notes.txt").write_text("unmodified companion")
        (source / "World1").mkdir()
        return source

    def test_backup_is_separate_and_changed_input_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            src = self.fill(root)
            cats, dirs, files = remaster.inventory(src)
            self.assertEqual(cats, {"Player": "Player", "Monster": "monster", "NPC": "NPC"})
            self.assertEqual(len(files), 9)
            remaster.require_domains(files)
            hashes = remaster.backup(src, root / "Backup", dirs, files)
            self.assertTrue((root / "Backup/monster/Empty").is_dir())
            self.assertFalse((root / "Backup/World1").exists())
            remaster.require_same_source(src, dirs, files, hashes)
            (src / "NPC/notes.txt").write_text("different companion")
            with self.assertRaisesRegex(remaster.BuildError, "changed"):
                remaster.require_same_source(src, dirs, files, hashes)
            self.assertEqual((root / "Backup/NPC/notes.txt").read_text(), "unmodified companion")

    def test_will_not_build_into_source_parent_source_subtree_or_existing(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            parent = Path(tmp)
            src = self.fill(parent)
            for det in [parent, src, src / "Nested", src / "Player"]:
                with self.subTest(det=det), self.assertRaises(remaster.BuildError):
                    remaster.independent_roots(src, det)
            with self.assertRaisesRegex(remaster.BuildError, "already exists"):
                remaster.independent_roots(src, self._existing(parent))
            remaster.independent_roots(src, parent / "fresh-output")

    def _existing(self, parent):
        p = parent / "already-used"
        p.mkdir()
        return p

    @unittest.skipIf(os.name == "nt", "case-sensitive test filesystem required")
    def test_no_symlink_or_case_collisions(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            parent = Path(tmp)
            src = self.fill(parent)
            alias = src / "NPC/Linked.bmd"
            alias.symlink_to(src / "Player/mesh.BmD")
            with self.assertRaisesRegex(remaster.BuildError, "Symbolic"):
                remaster.inventory(src)
            alias.unlink()
            (src / "NPC/MESH.bmd").touch()
            with self.assertRaisesRegex(remaster.BuildError, "Ambiguous"):
                remaster.inventory(src)

    def test_empty_folders_are_not_passing_asset_coverage(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            for d in remaster.CATEGORIES:
                (p / d).mkdir()
            _, _, fs = remaster.inventory(p)
            with self.assertRaisesRegex(remaster.BuildError, "incomplete"):
                remaster.require_domains(fs)


if __name__ == "__main__":
    unittest.main()
