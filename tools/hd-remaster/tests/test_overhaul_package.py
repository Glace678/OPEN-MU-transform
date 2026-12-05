"""Synthetic–only package/install contracts; no shipped game art or references."""

from __future__ import annotations

import csv
import hashlib
import json
from pathlib import Path
import stat
import struct
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import overhaul_package as p


def ozt(width: int, height: int, v: int, trailer: bytes = b"") -> bytes:
    header = bytearray(22)
    header[6] = 2
    struct.pack_into("<HHBB", header, 16, width, height, 32, 8)
    return bytes(header) + bytes([v, v + 1, v + 2, 255]) * width * height + trailer


def write(root: Path, rel: str, raw: bytes) -> Path:
    dest = root / rel
    dest.parent.mkdir(exist_ok=True, parents=True)
    dest.write_bytes(raw)
    return dest


class PackageTests(unittest.TestCase):
    def setUp(self) -> None:
        d = self.enterContext(tempfile.TemporaryDirectory())
        self.base = Path(d)
        self.client = self.base / "client"
        self.data = self.client / "Data"
        self.baked = self.base / "baked"
        self.refs = self.base / "refs"
        self.evidence = self.base / "evidence"
        self.out = self.base / "out"
        for present in (self.data, self.baked, self.refs, self.evidence):
            present.mkdir(parents=True)
        for route in ("Interface/UI.OZT", "World99/A.OZT", "Object1/B.OZT", "effect/Fx.ozT"):
            write(self.data, route, ozt(2, 2, 10))
            write(self.baked, route.lower(), ozt(4, 4, 98))
        self.stock = write(self.data, "Item/not-processed.OZT", ozt(2, 2, 50))
        write(self.baked, "Item/not-processed.OZT", self.stock.read_bytes())
        self.ref = write(self.refs, "Portrait.png", b"private-png-fixture")
        write(self.evidence, "art-references.csv", b"path,sha256\nPortrait.png,fixture\n")

    def build(self, **kwargs):
        return p.build(self.data, self.baked, self.out, references=self.refs, evidence=self.evidence, **kwargs)

    def manifest(self):
        return self.out / "packages.json"

    def test_reproducible_independently_extractable_parts_and_install(self) -> None:
        manifest = self.build(cap=450)
        self.assertEqual(manifest["assets"], 4)
        packages = manifest["packages"]
        self.assertEqual(sum(z["kind"] == "install" for z in packages), 4)
        self.assertGreaterEqual(sum(z["kind"] == "references" for z in packages), 1)
        self.assertEqual(p.verify(self.manifest()), manifest)
        for volume in packages:
            path = self.out / volume["file"]
            self.assertLess(path.stat().st_size, 450)
            self.assertEqual(p.digest_file(path), volume["sha256"])
            with zipfile.ZipFile(path) as z:
                self.assertEqual(z.namelist(), [v["path"] for v in volume["entries"]])
                if volume["kind"] == "install":
                    self.assertTrue(all(k.startswith(p.INSTALL_PREFIX) for k in z.namelist()))
                else:
                    self.assertTrue(all(not k.startswith("Data/") for k in z.namelist()))
        second = p.build(
            self.data, self.baked, self.base / "again", references=self.refs, evidence=self.evidence, cap=450
        )
        self.assertEqual(manifest, second)
        installed = p.install(self.manifest(), self.client)
        self.assertEqual(installed, manifest)
        self.assertEqual(self.stock.read_bytes(), ozt(2, 2, 50))
        file = self.client / p.INSTALL_PREFIX / "world99/a.ozt.mhd"
        self.assertEqual(file.read_bytes(), p.make_record("world99/a.ozt", ozt(2, 2, 10), ozt(4, 4, 98)))
        self.assertFalse((self.data / "HDCache/.rebuilt-v2-install.lock").exists())
        with self.assertRaises(FileExistsError):
            p.install(self.manifest(), self.client)

    def test_tampered_late_volume_sets_no_install_destination(self) -> None:
        manifest = self.build(cap=450)
        path = self.out / [o["file"] for o in manifest["packages"] if o["kind"] == "install"][-1]
        raw = bytearray(path.read_bytes())
        raw[120] ^= 0x33
        path.write_bytes(raw)
        with self.assertRaisesRegex(ValueError, "incorrect ZIP SHA-256"):
            p.install(self.manifest(), self.client)
        self.assertFalse((self.client / p.INSTALL_PREFIX).exists())
        self.assertEqual(list((self.data / "HDCache").iterdir()), [])
        self.assertEqual(self.stock.read_bytes(), ozt(2, 2, 50))

    def test_reference_archives_optional_on_delivery(self) -> None:
        manifest = self.build()
        for row in manifest["packages"]:
            if row["kind"] == "references":
                (self.out / row["file"]).unlink()
        with self.assertRaises(FileNotFoundError):
            p.verify(self.manifest())
        self.assertEqual(p.verify(self.manifest(), install_only=True)["assets"], 4)
        self.assertEqual(p.install(self.manifest(), self.client)["assets"], 4)

    def test_original_size_crc_and_rig_validation(self) -> None:
        source, goal = b"BMD\x0a\x01", b"BMD\x0c\x02"
        key = "player/armor.bmd"
        rig = b"BMD\x0a\x03"
        with self.assertRaisesRegex(ValueError, "missing.*rig"):
            p.make_record(key, source, goal)
        r = p.make_record(key, source, goal, rig)
        identity = {
            "player/armor.bmd": write(self.data, "Player/Armor.BMD", source),
            "player/player.bmd": write(self.data, "Player/Player.bmd", rig),
        }
        p.validate_record(key, r, identity)
        parts = p.HEADER.unpack_from(r)
        self.assertEqual(parts[:9], (b"MURMD002", 0, 5, p.crc(source), 5, p.crc(rig), len(goal), p.crc(goal), 0))
        self.assertEqual(parts[-1], p.crc(key.encode("utf-8")))
        identity["player/player.bmd"].write_bytes(b"BMD\x0a\x04")
        with self.assertRaisesRegex(ValueError, "size/CRC mismatch: player/player"):
            p.validate_record(key, r, identity)
        with self.assertRaisesRegex(ValueError, "identity"):
            p.validate_record("player/wrong.bmd", r)

    def test_source_mismatch_cannot_publish(self) -> None:
        self.build()
        write(self.data, "World99/A.OZT", ozt(2, 2, 19))
        with self.assertRaisesRegex(ValueError, "installed original size/CRC mismatch: world99"):
            p.install(self.manifest(), self.client)
        self.assertFalse((self.client / p.INSTALL_PREFIX).exists())

    def test_texture_logical_dimension_and_record_actual_size(self) -> None:
        original = ozt(3, 2, 1, b"legacy-footer")
        record = p.make_record("object1/b.ozt", original, ozt(12, 8, 55))
        self.assertEqual(p.HEADER.unpack_from(record)[-2], 12)
        p.validate_record("object1/b.ozt", record)
        for width, height in ((7, 4), (9, 6), (6, 5), (2, 2), (3, 2)):
            with self.subTest(width=width, height=height):
                with self.assertRaisesRegex(ValueError, "scale|scaling"):
                    p.make_record("object1/b.ozt", original, ozt(width, height, 55))

    def evidence_csv(self, name, rows):
        with (self.evidence / name).open("w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, rows[0].keys())
            w.writeheader()
            w.writerows(rows)

    def complete_evidence(self):
        digest = p.digest_file(self.ref)
        output = p.asset_index(self.baked)
        original = p.asset_index(self.data)
        rows = []
        for key, child in output.items():
            if "not-processed" in key:
                continue
            rows.append(
                {
                    "path": key,
                    "status": "baked",
                    "source_sha256": p.digest_file(original[key]),
                    "output_sha256": p.digest_file(child),
                    "method": "imagegen-registered" if key.startswith("interface/") else "deterministic",
                    "reference_sha256": digest if key.startswith("interface/") else "",
                }
            )
        self.evidence_csv("textures.csv", rows)
        image = next(x for x in rows if x["method"] == "imagegen-registered")
        self.evidence_csv(
            "art-references.csv",
            [
                {
                    "path": image["path"],
                    "file_name": self.ref.name,
                    "status": "accepted",
                    "sha256": digest,
                    "baked_output_sha256": image["output_sha256"],
                    "tool_provenance": "OpenAI built-in ImageGen",
                }
            ],
        )

    def test_package_cross_checks_actual_generated_and_deterministic_lineage(self) -> None:
        self.complete_evidence()
        manifest = self.build(require_evidence=True)
        self.assertEqual(
            manifest["verified_evidence"],
            {"registered_candidates": 1, "accepted_references": 1, "imagegen_baked": 1},
        )

    def test_package_rejects_stale_candidate_and_changed_baked_bytes(self) -> None:
        self.complete_evidence()
        valid = self.ref.read_bytes()
        self.ref.write_bytes(valid + b"x")
        with self.assertRaisesRegex(ValueError, "differs from evidence"):
            self.build(require_evidence=True)
        self.ref.write_bytes(valid)
        (self.baked / "interface/ui.ozt").write_bytes(ozt(4, 4, 48))
        with self.assertRaisesRegex(ValueError, "differs from evidence"):
            self.build(require_evidence=True)

    def test_path_validation_and_route_range(self) -> None:
        for key in (
            "object1/",
            "object00/a.ozt",
            "world100/a.ozt",
            "npc/../a.ozt",
            "player//a.ozt",
            "logo/a:input.ozt",
            "skill/aux.ozt",
            "item/test /a.ozt",
            "monster/a.ozi",
            "effect\\a.ozt",
        ):
            with self.subTest(key=key):
                with self.assertRaises(ValueError):
                    p.check_asset_key(key)
        for key in (
            "interface/a.ozj",
            "logo/a.ozt",
            "player/player.bmd",
            "npc/store/model.bmd",
            "item/a.ozj",
            "monster/a.ozt",
            "effect/a.ozj",
            "skill/a.ozt",
            "world1/a.ozj",
            "world99/a.ozj",
            "object99/a.bmd",
        ):
            self.assertIsInstance(p.check_asset_key(key), int)

    def test_limit_and_package_build_rollback(self) -> None:
        with self.assertRaisesRegex(ValueError, "cannot fit in a single volume"):
            self.build(cap=170)
        self.assertFalse(self.out.exists())
        self.assertFalse(list(self.base.glob(".v2-pack-*")))

    def test_manifest_cannot_escape_or_duplicate(self) -> None:
        manifest = self.build()
        bad = manifest["packages"][0]["entries"][0].copy()
        bad["path"] = "Data/HDCache/Rebuilt-v2/player/../overwrite.ozt.mhd"
        manifest["packages"][0]["entries"][0] = bad
        self.manifest().write_text(json.dumps(manifest), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "unsafe"):
            p.verify(self.manifest())

    def test_zip_symlink_metadata_is_refused_even_with_current_archive_hash(self) -> None:
        manifest = self.build()
        archive = manifest["packages"][0]
        f = self.out / archive["file"]
        with zipfile.ZipFile(f) as z:
            pairs = [(i, z.read(i)) for i in z.infolist()]
        with zipfile.ZipFile(f, "w") as z:
            for n, (i, raw) in enumerate(pairs):
                if n == 0:
                    i.external_attr = (stat.S_IFLNK | 0o777) << 16
                z.writestr(i, raw)
        archive.update(bytes=f.stat().st_size, sha256=hashlib.sha256(f.read_bytes()).hexdigest())
        self.manifest().write_text(json.dumps(manifest), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "unexpected ZIP member"):
            p.verify(self.manifest())


if __name__ == "__main__":
    unittest.main()
