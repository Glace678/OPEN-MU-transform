import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import overhaul_package as pack
from overhaul import coverage_pack as coverage


def texture(size, value):
    header = bytearray(22)
    struct.pack_into("<HHBB", header, 16, size, size, 32, 8)
    header[6] = 2
    return header + bytes([value, 30, 40, 255]) * size * size


class BatchInstall(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.client = self.root / "client"
        self.data = self.client / "Data"
        for key in ("Player/a.ozt", "Object1/b.ozt", "World1/c.ozt"):
            dest = self.data / key
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(texture(2, 10))
        self.base = self.make("base", {"Player/a.ozt": 11, "Object1/b.ozt": 12})
        pack.install(self.base, self.client)
        # A previously installed base can be large; only its manifest is needed.
        for archive in self.base.parent.glob("*.zip"):
            archive.unlink()
        self.target = self.data / "HDCache/Rebuilt-v2"
        self.batch = self.make("batch", {"Player/a.ozt": 70, "World1/c.ozt": 71})

    def make(self, name, values):
        raw = self.root / f"{name}-raw"
        for key, value in values.items():
            dest = raw / key
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(texture(4, value))
        release = self.root / name
        pack.build(self.data, raw, release)
        return release / "packages.json"

    def snapshot(self):
        return {x.relative_to(self.target).as_posix(): x.read_bytes()
                for x in self.target.rglob("*.mhd")}

    def test_merge_with_only_old_manifest_and_follow_on_batch(self):
        orig = self.snapshot()
        result = coverage.install_batch(self.client, [self.base], self.batch,
                                        batch_sha256=pack.digest_file(self.batch))
        first = self.snapshot()
        self.assertEqual((result["added"], result["updated"], result["after"]), (1, 1, 3))
        self.assertNotEqual(first["player/a.ozt.mhd"], orig["player/a.ozt.mhd"])
        self.assertEqual(first["object1/b.ozt.mhd"], orig["object1/b.ozt.mhd"])
        self.assertEqual((self.data / "Player/a.ozt").read_bytes(), texture(2, 10))
        later = self.make("later", {"Object1/b.ozt": 100})
        for file in self.batch.parent.glob("*.zip"):
            file.unlink()
        coverage.install_batch(self.client, [self.base, self.batch], later)
        self.assertNotEqual(self.snapshot()["object1/b.ozt.mhd"], orig["object1/b.ozt.mhd"])
        self.assertEqual(self.snapshot()["world1/c.ozt.mhd"], first["world1/c.ozt.mhd"])

    def test_wrong_history_or_bad_manifest_leaves_original_untouched(self):
        orig = self.snapshot()
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            coverage.install_batch(self.client, [self.base], self.batch, batch_sha256="0"*64)
        with self.assertRaisesRegex(ValueError, "untracked|mismatch|absent"):
            coverage.install_batch(self.client, [self.batch], self.base)
        self.assertEqual(self.snapshot(), orig)

    def test_corrupt_zip_or_original_rejected_without_publication(self):
        orig = self.snapshot()
        archive = next(self.batch.parent.glob("*.zip"))
        intact = archive.read_bytes()
        archive.write_bytes(intact[:-1] + bytes([intact[-1] ^ 1]))
        with self.assertRaisesRegex(ValueError, "ZIP SHA-256"):
            coverage.install_batch(self.client, [self.base], self.batch)
        archive.write_bytes(intact)
        (self.data / "World1/c.ozt").write_bytes(texture(2, 90))
        with self.assertRaisesRegex(ValueError, "original size/CRC"):
            coverage.install_batch(self.client, [self.base], self.batch)
        self.assertEqual(self.snapshot(), orig)

    def test_preserves_unmanaged_overlay_by_refusing_to_publish(self):
        extra = self.target / "player/custom.ozt.mhd"
        extra.write_bytes(b"LOCAL")
        with self.assertRaisesRegex(ValueError, "untracked"):
            coverage.install_batch(self.client, [self.base], self.batch)
        self.assertEqual(extra.read_bytes(), b"LOCAL")

    def test_refuses_existing_lock_and_preserves_interrupted_backup(self):
        before = self.snapshot()
        lock = self.target.parent / ".rebuilt-v2-install.lock"
        lock.touch()
        with self.assertRaises(FileExistsError):
            coverage.install_batch(self.client, [self.base], self.batch)
        self.assertTrue(lock.is_file())
        self.assertEqual(self.snapshot(), before)
        lock.unlink()
        backup = self.target.with_name(".rebuilt-v2-coverage-backup")
        self.target.rename(backup)
        with self.assertRaisesRegex(FileExistsError, "unresolved prior backup"):
            coverage.install_batch(self.client, [self.base], self.batch)
        self.assertTrue(backup.is_dir())
        self.assertFalse(self.target.exists())

    def test_rename_failure_restores_old_tree(self):
        before = self.snapshot()
        real_rename = Path.rename

        def rename(path, dest):
            if path.name.startswith(".v2-coverage-"):
                raise OSError("synthetic publication failure")
            return real_rename(path, dest)

        with patch.object(Path, "rename", rename), self.assertRaisesRegex(OSError, "synthetic"):
            coverage.install_batch(self.client, [self.base], self.batch)
        self.assertEqual(self.snapshot(), before)
        self.assertFalse((self.target.parent / ".rebuilt-v2-coverage-backup").exists())
        self.assertFalse((self.target.parent / ".rebuilt-v2-install.lock").exists())


if __name__ == "__main__":
    unittest.main()
