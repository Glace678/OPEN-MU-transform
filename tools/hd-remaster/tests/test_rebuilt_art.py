"""Exercise the rebuilt asset material and packed-surface contracts with synthetic inputs."""

import struct
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(HERE / "remodel"), str(HERE)]
from PIL import Image
import numpy as np
import catalog, pack, profiles, surface, textures


class RebuiltTests(unittest.TestCase):
    def test_source_companion_is_not_a_weapon(self) -> None:
        self.assertEqual(catalog.classify_header("Item/Itemtest.bmd", bytes.fromhex("39661352")), "item-table")
        with self.assertRaises(ValueError):
            catalog.classify_header("Item/Axe01.bmd", bytes.fromhex("39661352"))
        for stem, family in [
            ("CW_Mace", "scepter"),
            ("HDK_Staff", "staff"),
            ("Mace11", "scepter"),
            ("crosssheild", "shield"),
            ("gamble_scyder01", "spear"),
        ]:
            self.assertEqual(catalog.weapon_family(stem), family)
        self.assertIsNone(catalog.weapon_family("gamble_bowx01"))

    def test_facial_landmarks_and_polarity(self) -> None:
        self.assertGreater(len(profiles.landmarks("skin_wizard_01.jpg")), 30)
        self.assertGreater(profiles.face_height(0, 0.6), profiles.face_height(0.49, 0))
        self.assertEqual(profiles.landmarks("helmet-metal.jpg"), [])
        self.assertEqual(profiles.face_height(3, 3), 0)

    def test_disk_registration_and_original_crc(self) -> None:
        data = pack.record("Item/Magic.OzT", b"source", b"result", dimension=1024)
        magic, kind, slen, scrc, rlen, rcrc, olen, ocrc, dim, pcrc = pack.HEADER.unpack_from(data)
        self.assertEqual((magic, kind, slen, rlen, olen, dim), (b"MURMD001", 2, 6, 0, 6, 1024))
        self.assertEqual(
            (scrc, ocrc, pcrc), (pack.crc(b"source"), pack.crc(b"result"), pack.crc(b"item/magic.ozt"))
        )

    def test_tga_24_bit_repair_is_opaque_and_bottom_up(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "old.ozt"
            h = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 24, 0, 0, 1, 2, 24, 0)
            p.write_bytes(b"abcd" + h + b"\x00\x00\xff\xff\x00\x00")
            self.assertEqual(list(surface.read_source(p).getdata()), [(0, 0, 255, 255), (255, 0, 0, 255)])
            p.write_bytes(p.read_bytes()[:-2])
            with self.assertRaisesRegex(ValueError, "truncated"):
                surface.read_source(p)

    def test_alpha_holes_and_black_core_survive_round_trip(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            a = np.zeros((32, 32, 4), np.uint8)
            a[8:24, 8:24] = [20, 100, 180, 255]
            for ext, arr in [("ozt", a), ("ozj", a[:, :, :3])]:
                p = root / ("asset." + ext)
                q = root / ("out." + ext)
                p.write_bytes(textures._encode(Image.fromarray(arr), bytes(24), "." + ext))
                row = surface.rebuild(p, q, "Item/" + p.name, ["Item/Test.bmd"], [], size=1024)
                final = surface.read_source(q)
                self.assertEqual(final.size, (1024, 1024))
                if ext == "ozj":
                    self.assertEqual(row['black_tile_peak'], 0)
                else:
                    self.assertEqual(final.getpixel((4, 4))[3], 0)

    def test_source_out_of_bounds_prevented(self) -> None:
        with self.assertRaises(ValueError):
            catalog.materials._parts("../outside")
        self.assertEqual(surface.target(Image.new("RGB", (173, 39)), 1024), (692, 156))


if __name__ == "__main__":
    unittest.main()
