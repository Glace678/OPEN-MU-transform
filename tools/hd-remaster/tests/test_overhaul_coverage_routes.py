"""Only exact, reviewed fixed rectangles can join the native HD bake."""
from argparse import Namespace
from pathlib import Path
import unittest

from PIL import Image

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "overhaul"))
import bake
import coverage_routes as routes
import textures
import uv


class FixedRoutesTest(unittest.TestCase):
    def test_explicit_routes_only(self):
        self.assertIs(routes.exact_route("World1/mini_map.OZT"), routes.MINIMAP)
        self.assertIs(routes.exact_route("World2/mini_map.OZT"), routes.MINIMAP)
        self.assertIs(routes.exact_route("Object39/k_effect_01.OZJ"), routes.KANTURU)
        self.assertIsNone(routes.exact_route("World3/mini_map.OZT"))
        self.assertIsNone(routes.exact_route("Object38/k_effect_01.OZJ"))
        self.assertIsNone(routes.exact_route("World1/mini_map.OZJ"))

    def test_plan_cannot_change_attested_blend_or_wrap(self):
        self.assertEqual(bake._material_policy({}, "Object39/k_effect_01.OZJ", None), (True, False))
        self.assertEqual(bake._material_policy({}, "World2/mini_map.OZT", None), (False, False))
        with self.assertRaisesRegex(ValueError, "cannot override the audited blend"):
            bake._material_policy({"additive": False}, "Object39/k_effect_01.OZJ", None)
        with self.assertRaisesRegex(ValueError, "cannot override the audited clamp"):
            bake._material_policy({"tileable": True}, "World2/mini_map.OZT", None)

    def test_new_bmd_consumer_disables_fixed_attestation(self):
        record = uv.UvRecord(users={"World1/atlas-user.BMD"})
        with self.assertRaisesRegex(ValueError, "new BMD consumer"):
            bake._material_policy({}, "World1/mini_map.OZT", record)

    def test_unattested_world_map_still_requires_layout(self):
        source = Image.new("RGBA", (32, 32), (64, 40, 180, 255))
        payload = textures._encode(source, bytes(22), ".ozt")
        args = Namespace(scale=4, max_side=2048, strict_additive=True)
        with self.assertRaisesRegex(ValueError, "no authoritative original BMD UV"):
            bake.bake_one(Path("."), "World3/mini_map.OZT", {}, payload, source.convert("RGB"), None, args)

    def test_minimap_stays_alpha_and_retains_logical_gpu_ratio(self):
        source = Image.new("RGBA", (13, 9), (64, 40, 180, 220))
        payload = textures._encode(source, bytes(22), ".ozt")
        args = Namespace(scale=4, max_side=2048, strict_additive=True)
        blob, row = bake.bake_one(Path("."), "World2/mini_map.OZT", {}, payload, None, None, args)
        result = textures._decode(blob, ".ozt", canonical=True)
        self.assertEqual((row["source_width"], row["source_height"]), (13, 9))
        self.assertEqual(result.size, (52, 36))
        self.assertEqual(uv.pot(source.size), (16, 16))
        self.assertEqual(uv.pot(result.size), (64, 64))
        self.assertEqual(result.getchannel("A").getextrema(), (220, 220))
        with self.assertRaisesRegex(textures.TextureError, "alter logical UV padding"):
            routes.validate_layout(routes.MINIMAP, source, (52, 37), uv.pot)

    def test_additive_proof_is_mandatory(self):
        import numpy as np
        with self.assertRaisesRegex(textures.TextureError, "requires a source black mask"):
            routes.verify_current_jpeg(b"", (4, 4), np.zeros((4, 4), dtype=bool))


if __name__ == "__main__":
    unittest.main()
