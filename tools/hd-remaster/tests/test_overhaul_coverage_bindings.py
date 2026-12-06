"""Only reviewed exact model path, texture directory and BMD slot join."""
from pathlib import Path
import tempfile
from types import SimpleNamespace as NS
import unittest
from unittest.mock import patch

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "overhaul"))
import bake
import coverage_bindings as bindings
import uv


def triangle_model(texture, slot=0, edge=1.0):
    mesh = NS(texture_name=texture, texture=slot,
              faces=[NS(uvs=(0, 1, 2))], uvs=[(0., 0.), (edge, 0.), (0., 1.)])
    empty = NS(texture_name=b"unused.jpg", texture=0, faces=[], uvs=[])
    return NS(meshes=[empty] * slot + [mesh])


class CrossDirectoryBindingsTest(unittest.TestCase):
    def setUp(self):
        folder = self.enterContext(tempfile.TemporaryDirectory())
        self.data = Path(folder).resolve() / "Data"
        for name in ("Player", "Item", "NPC", "Item/Nested"):
            (self.data / name).mkdir(parents=True, exist_ok=True)
        self.model = self.data / "Item/SwordL33.bmd"
        self.model.touch()
        self.target = "player/spweapon.ozj"
        (self.data / "Player/SPweapon.OZJ").touch()

    def test_uses_reviewed_mesh_slot_for_exact_model_and_texture(self):
        with patch.object(uv.bmd, "load", return_value=triangle_model(b"SPweapon.JPG", slot=1)) as load:
            out, diagnostics = uv.collect(self.data, {self.target})
        load.assert_called_once_with(self.model)
        self.assertEqual(out[self.target].users, {"Item/SwordL33.bmd"})
        self.assertFalse(out[self.target].needs_repeat_review)
        self.assertEqual(diagnostics["reviewed_cross_domain_models"], 1)

    def test_same_basename_wrong_folders_do_not_authorize(self):
        self.model.unlink()
        (self.data / "Item/Nested/SwordL33.bmd").touch()
        (self.data / "NPC/SwordL33.bmd").touch()
        with patch.object(uv.bmd, "load", return_value=triangle_model(b"SPweapon.jpg", slot=1)) as load:
            out, _ = uv.collect(self.data, {self.target})
        self.assertNotIn(self.target, out)
        load.assert_not_called()

    def test_changed_slot_filename_or_out_of_range_geometry_is_rejected(self):
        replacements = [triangle_model(b"SPweapon.jpg", slot=0),
                        triangle_model(b"other/SPweapon.jpg", slot=1),
                        triangle_model(b"SPweapon.jpg", slot=1, edge=1.9)]
        for model in replacements:
            with self.subTest(model=model), patch.object(uv.bmd, "load", return_value=model):
                out, _ = uv.collect(self.data, {self.target})
                self.assertNotIn(self.target, out)

    def test_does_not_replace_old_same_domain_record(self):
        same = self.data / "Player/local.bmd"
        same.touch()
        parsed = triangle_model(b"SPweapon.jpg", slot=1)
        with patch.object(uv.bmd, "load", return_value=parsed):
            out, _ = uv.collect(self.data, {self.target})
        self.assertEqual(out[self.target].users, {"Player/local.bmd", "Item/SwordL33.bmd"})

    def test_binding_source_bytes_change_cache_identity(self):
        first, targets = bake._uv_source_identity(self.data)
        copy = self.data.parent / "bindings_fixture.py"
        copy.write_bytes(Path(bindings.__file__).read_bytes() + b"\n# changed literal audit proof\n")
        with patch.object(bindings, "__file__", str(copy)):
            second, same = bake._uv_source_identity(self.data)
        self.assertEqual(targets, same)
        self.assertNotEqual(first, second)


if __name__ == "__main__":
    unittest.main()
