"""Headless camera/UV/PNG smoke using a wire-format triangle, never game evidence."""
import dataclasses
from pathlib import Path
import struct
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_bmd import wire_fixture
from compare import inspect_pair

import bmd
import bpy
import compare_blender as comparison


def main():
    with tempfile.TemporaryDirectory(prefix="hd-comparison-format-test-") as temporary:
        root = Path(temporary)
        raw, skeleton = wire_fixture()
        base = bmd.decode(raw)
        try:
            comparison.choose_poses({"id": "root-only"}, (base, [(base.meshes[0], None)]))
        except ValueError as exc:
            assert "no meaningful pose change" in str(exc)
        else:
            raise AssertionError("Root-only animation was accepted as joint motion")
        raw = bytearray(raw)
        child_key_1_x = len(raw) - len(skeleton) + 27 + 83 + 35 + 12
        struct.pack_into("<f", raw, child_key_1_x, 2.4)
        model = bmd.decode(bytes(raw))
        mesh = model.meshes[0]
        mesh.vertices[0] = dataclasses.replace(mesh.vertices[0], node=1)
        mesh.texture_name = b"format_fixture.tga".ljust(32, b"\0")
        payload = struct.pack("<4sBBBHHBHHHHBB", b"PACK", 0, 0, 0, 0, 0, 0, 0, 0, 3, 2, 32, 0)
        # NPOT, left-origin, bottom-origin input with deliberately nonstandard
        # source TGA type/descriptor, as allowed by the native raw BGRA reader.
        payload += bytes((20, 55, 245, 255)) * 3 + bytes((55, 60, 5, 255)) * 3
        for label in ("original", "remastered"):
            files = root / label / "Npc"
            files.mkdir(parents=True)
            (files / "WireFixture.bmd").write_bytes(bmd.encode(model))
            (files / "format_fixture.OZT").write_bytes(payload)
        out = root / "evidence"
        out.mkdir()
        conversion_suffix, conversion_buffer = comparison.unpack_texture(root / "original/Npc/format_fixture.OZT")
        assert conversion_suffix == ".tga" and conversion_buffer[2] == 2
        assert conversion_buffer[17] == 8 and conversion_buffer[18:] == payload[22:]

        configure = comparison.configure

        def fast_configure(scene):
            configure(scene)
            scene.render.resolution_percentage = 20

        comparison.configure = fast_configure
        record = comparison.render_sample(
            {label: str(root / label) for label in ("original", "remastered")},
            {"id": "format-smoke", "kind": "npc", "model": "NPC/WireFixture.bmd"}, out, root)
        assert record["triangles"] == [1, 1]
        assert [row["keyframe"] for row in record["files"]] == [0, 0, 1, 1]
        for row in record["files"]:
            image = bpy.data.images.load(str(out / row["file"]))
            assert tuple(image.size) == (384, 216)
            w, h = image.size
            pixels = list(image.pixels)
            assert row["checks"]["silhouette_iou"] >= 0.88, row
            if row["view"] != "rest/textured":
                continue
            half = w // 2
            for negative in ("blank", "shift", "bright"):
                perturbed = list(pixels)
                for y in range(h):
                    for x in range(half, w):
                        pos = 4 * (y * w + x)
                        if negative == "blank":
                            perturbed[pos + 3] = 0.0
                        elif negative == "shift":
                            source = x - half // 5
                            a = 4 * (y * w + source)
                            perturbed[pos:pos + 4] = pixels[a:a + 4] if source >= half else [0.0] * 4
                        else:
                            perturbed[pos:pos + 3] = [1.0] * 3
                try:
                    inspect_pair(w, h, perturbed, textured=True)
                except ValueError as exc:
                    expected = {"blank": "Blank", "shift": "Silhouette drift", "bright": "Global color drift"}
                    assert expected[negative] in str(exc), (negative, exc)
                else:
                    raise AssertionError(f"{negative} capture was accepted")
    print("PASS: Blender CPU comparison camera, two poses, OZT/NPOT and positive/blank/shifted/bright RGBA evidence gates (format fixture only)")


if __name__ == "__main__":
    main()
