"""Native offline CLI integration. Artificial headers are not game artwork."""
from pathlib import Path
import os
import subprocess
import struct
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
exe = Path(sys.argv.pop(1)).resolve(strict=True)
repo = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(repo / "tools/hd-remaster/tests"))
from test_bmd import wire_fixture
import bmd


def texture(width=5, height=7):
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, width, height, 32, 8)
    pixels = bytes((90, 100, 110, 255)) * width * height
    return b"OZT!" + header + pixels


class NativeCli(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()
        self.source, self.output = self.root / "Data", self.root / "Out"
        for group in ("Player", "Monster", "nPc"):
            (self.source / group).mkdir(parents=True)
            wire = wire_fixture(quad=True, version=0xC)[0] if group == "Monster" else wire_fixture()[0]
            (self.source / group / "unit_model.BMD").write_bytes(wire)
            (self.source / group / "unit.OZT").write_bytes(texture())
        self.companion = self.source / "Player/equipment.ini"
        self.companion.write_bytes(b"; unit fixture\r\n\x00\x07")

    def invoke(self, *args, output=None):
        opts = [str(exe), "--input", str(self.source), "--output", str(output or self.output), *args]
        return subprocess.run(opts, capture_output=True, encoding="utf-8", errors="replace", timeout=60)

    def test_publish_complete_repeatable_case_preserving_tree(self):
        files_before = {p.relative_to(self.source): p.read_bytes() for p in self.source.rglob("*") if p.is_file()}
        result = self.invoke("--scale", "2", "--max-size", "1024")
        self.assertEqual(result.returncode, 0, (result.stdout, result.stderr))
        self.assertIn("BMD models: 3; changed:", result.stdout)
        self.assertIn("Textures: 3", result.stdout)
        self.assertIn("3 at 2x", result.stdout)
        for p, content in files_before.items():
            self.assertEqual((self.source / p).read_bytes(), content)
            baked = (self.output / p).read_bytes()
            if p.suffix == ".OZT":
                self.assertEqual(struct.unpack_from("<HH", baked, 16), (10, 14))
            elif p.suffix == ".BMD":
                old, new = bmd.decode(content), bmd.decode(baked)
                self.assertEqual(old.version, new.version)
                self.assertEqual(old.skeleton_bytes, new.skeleton_bytes)
                self.assertTrue(all(face.polygon == 3 for face in new.meshes[0].faces))
                if p.parts[0] == "Monster":
                    self.assertGreater(len(new.meshes[0].faces), 2)
            else:
                self.assertEqual(baked, content)
        self.assertEqual(set(files_before), {p.relative_to(self.output) for p in self.output.rglob("*") if p.is_file()})
        second = self.root / "Output 高清"
        self.assertEqual(self.invoke("--scale", "2", "--max-size", "1024", output=second).returncode, 0)
        self.assertEqual((self.output / "nPc/unit.OZT").read_bytes(), (second / "nPc/unit.OZT").read_bytes())

    def test_existing_and_nested_output_are_never_overwritten(self):
        self.output.mkdir()
        sentinel = self.output / "sentinel"
        sentinel.write_bytes(b"keep")
        self.assertNotEqual(self.invoke().returncode, 0)
        self.assertEqual(sentinel.read_bytes(), b"keep")
        self.assertNotEqual(self.invoke(output=self.source / "nested").returncode, 0)
        self.assertFalse((self.source / "nested").exists())

    def test_malformed_asset_leaves_no_published_or_staged_tree(self):
        (self.source / "nPc/unit.OZT").write_bytes(texture()[:-1])
        result = self.invoke()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("no output was published", result.stderr)
        self.assertIn("nPc/unit.OZT", result.stderr)
        self.assertFalse(self.output.exists())
        self.assertFalse(list(self.root.glob(".muhd-stage-*")))

    def test_one_publisher_owns_the_shared_destination(self):
        command = [str(exe), "--input", str(self.source), "--output", str(self.output)]
        with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as first:
            with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as second:
                one = first.communicate(timeout=60)
                two = second.communicate(timeout=60)
        self.assertEqual(sorted((first.returncode, second.returncode)), [0, 1], (one, two))
        self.assertTrue((self.output / "Player/unit.OZT").is_file())
        self.assertFalse(list(self.root.glob(".muhd-stage-*")))

    def test_never_claims_coverage_from_empty_category_or_bad_cli(self):
        (self.source / "Player/unit.OZT").unlink()
        result = self.invoke()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("assets are absent", result.stderr)
        self.assertFalse(self.output.exists())
        self.assertEqual(self.invoke("--max-size", "0").returncode, 2)
        self.assertEqual(self.invoke("--scale", "2", "--scale", "4").returncode, 2)

    @unittest.skipUnless(os.name == "posix", "requires POSIX symlink fixtures")
    def test_path_ambiguity_and_symlink_are_refused(self):
        alias = self.source / "Player/EQUIPMENT.INI"
        if not alias.exists():
            alias.write_bytes(b"ambiguous")
            self.assertNotEqual(self.invoke().returncode, 0)
            alias.unlink()
        (self.source / "Player/external.ini").symlink_to(self.companion)
        outcome = self.invoke()
        self.assertNotEqual(outcome.returncode, 0)
        self.assertIn("Symbolic link", outcome.stderr)
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
