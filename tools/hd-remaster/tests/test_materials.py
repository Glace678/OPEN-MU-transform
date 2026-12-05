"""Tests use minimal wire fixtures, not original game artwork."""

from pathlib import Path
import tempfile
import unittest

from test_bmd import wire_fixture
import bmd
import materials


class MaterialsTests(unittest.TestCase):
    def setUp(self) -> None:
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.data = Path(scratch.name)

    def put(self, path, payload=b"temporary non-image path fixture"):
        target = self.data / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(payload)

    def model(self, file, name):
        asset = bmd.decode(wire_fixture()[0])
        asset.meshes[0].texture_name = name.ljust(32, b"\0")
        self.put(file, bmd.encode(asset))
        return file

    def test_cross_map_and_external_and_nonactive_branch(self) -> None:
        one = self.model("Monster/Monster71.bmd", b"knight.jpg")
        two = self.model("Monster/Monster75.bmd", b"stone.tga")
        self.put("Npc/KNIGHT.ozj")
        self.put("Object31/stone.OZT")
        self.put("Monster/stone.OZT")
        refs, external = materials.audit(self.data, [two, one])
        self.assertEqual(external, ["Object31/stone.OZT"])
        self.assertEqual(refs[one][0]["routes"][0]["resolved"], "Npc/KNIGHT.ozj")
        self.assertIsNone(refs[one][0]["routes"][1]["resolved"])
        self.assertEqual(refs[two][0]["routes"][1]["resolved"], "Monster/stone.OZT")

    def test_missing_primary_does_not_search_default_or_same_name(self) -> None:
        path = self.model("Monster/Monster75.bmd", b"stone.tga")
        self.put("Monster/stone.OZT")
        self.put("Elsewhere/stone.OZT")
        with self.assertRaisesRegex(materials.MaterialError, "Object31/stone.OZT") as caught:
            materials.audit(self.data, [path])
        ledger = caught.exception.references[path][0]["routes"]
        self.assertIn("error", ledger[0])

    def test_known_nested_npc_route_and_confirmed_cache_precedence(self) -> None:
        path = self.model("Npc/cherryblossom/sakuratree.bmd", b"leaf.tga")
        self.put("Npc/cherryblossom/leaf.ozt")
        refs, _ = materials.audit(self.data, [path])
        route = refs[path][0]["routes"][-1]
        self.assertEqual(route["resolved"], "Npc/cherryblossom/leaf.ozt")
        self.assertIn("cache", route["source"])
        self.put("Npc/leaf.ozt")
        refs, _ = materials.audit(self.data, [path])
        self.assertEqual(refs[path][0]["routes"][-1]["resolved"], "Npc/leaf.ozt")

    def test_helper_item_and_player_shared_exact_alias(self) -> None:
        helper = self.model("Player/Helper04.bmd", b"dragon.jpg")
        self.put("Skill/dragon.OZJ")
        armor = self.model("Player/ArmorMale01.bmd", b"msword03.tga")
        self.put("Item/msword03.OZT")
        refs, added = materials.audit(self.data, [armor, helper])
        self.assertIn("preload", refs[armor][0]["routes"][0]["source"])
        self.assertEqual(added, ["Item/msword03.OZT", "Skill/dragon.OZJ"])

    def test_hide_is_case_sensitive_and_synthetic_empty_is_explicit(self) -> None:
        hid = self.model("Npc/first.bmd", b"hid.png")
        empty = self.model("Npc/second.bmd", b"")
        refs, _ = materials.audit(self.data, [hid, empty])
        self.assertEqual(refs[hid][0]["kind"], "hidden-bitmap")
        self.assertEqual(refs[empty][0]["kind"], "empty-bitmap-unknown")
        caps = self.model("Npc/third.bmd", b"HID.png")
        with self.assertRaisesRegex(materials.MaterialError, "unsupported texture"):
            materials.audit(self.data, [caps])

    def test_loader_discards_byte_31_case_collision_and_symlink(self) -> None:
        virtual = b"x" * 27 + b".jpg"
        path = self.model("Npc/model.bmd", virtual + b"!")
        self.put("Npc/" + "x" * 27 + ".OZJ")
        self.assertTrue(materials.audit(self.data, [path])[0][path])
        self.put("Npc/" + "x" * 27 + ".ozj")
        if len(list((self.data / "Npc").glob("x*"))) > 1:
            with self.assertRaisesRegex(materials.MaterialError, "case collision"):
                materials.audit(self.data, [path])
        bad = self.model("Npc/sym.bmd", b"link.tga")
        try:
            (self.data / "Npc/link.OZT").symlink_to("/etc/passwd")
        except OSError:
            pass
        else:
            with self.assertRaisesRegex(materials.MaterialError, "symlink"):
                materials.audit(self.data, [bad])

    def test_traversal_and_unproven_nested_dispatch_are_blocked(self) -> None:
        bad = self.model("Npc/bad.bmd", b"..\\Secret\\foo.jpg")
        with self.assertRaisesRegex(materials.MaterialError, "unsafe asset path"):
            materials.audit(self.data, [bad])
        unknown = self.model("Npc/Other/bad.bmd", b"target.jpg")
        self.put("Npc/Other/target.OZJ")
        with self.assertRaisesRegex(materials.MaterialError, "unknown model dispatch"):
            materials.audit(self.data, [unknown])

    def test_little_santa_all_eight_rewritten_exact_material_names(self) -> None:
        path = self.model("NPC/XMasSanta.bmd", b"ABCDEFGHI.jpg")
        for index in range(1, 9):
            self.put(f"NPC/ABCDEFGHI{index}.OZJ")
        refs, _ = materials.audit(self.data, [path])
        self.assertEqual(len(refs[path][0]["routes"]), 8)
        self.assertEqual(refs[path][0]["routes"][7]["resolved"], "NPC/ABCDEFGHI8.OZJ")
