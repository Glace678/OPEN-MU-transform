"""Headless camera/UV/PNG smoke using a wire-format triangle, never game evidence."""

from __future__ import annotations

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


def additive_pixels(root: Path) -> list:
    """Use the production BMD comparison material on a real Cycles canvas."""
    comparison.clear()
    scene = bpy.context.scene
    comparison.configure(scene)
    scene.render.resolution_x = scene.render.resolution_y = 128
    scene.render.resolution_percentage = 100
    scene.cycles.samples = 16
    camera_data = bpy.data.cameras.new("Additive test camera")
    camera = bpy.data.objects.new("Additive test camera", camera_data)
    scene.collection.objects.link(camera)
    camera.location = (0, 0, 3)
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = 4
    scene.camera = camera

    def plane(name, left, right, height, material):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(
            [(left, -2, height), (right, -2, height), (right, 2, height), (left, 2, height)], [], [(0, 1, 2, 3)]
        )
        mesh.update()
        uv = mesh.uv_layers.new()
        for i, value in enumerate([(0, 0), (1, 0), (1, 1), (0, 1)]):
            uv.data[i].uv = value
        mesh.materials.append(material)
        obj = bpy.data.objects.new(name, mesh)
        scene.collection.objects.link(obj)
        return obj

    blue = bpy.data.materials.new("Known opaque blue surface")
    blue.use_nodes = True
    emission = blue.node_tree.nodes.new("ShaderNodeEmission")
    emission.inputs["Color"].default_value = (0.025, 0.12, 0.4, 1)
    blue.node_tree.links.new(emission.outputs[0], blue.node_tree.nodes.get("Material Output").inputs["Surface"])
    plane("Rear blue panel", -2, 0, 0, blue)
    rgb = bpy.data.images.new("Fixture only RGB", width=32, height=32, alpha=False)
    rgb.pixels[:] = [
        value
        for y in range(32)
        for x in range(32)
        for value in ((0.78, 0.2, 0.04, 1) if 12 <= y < 20 and (4 <= x < 12 or 20 <= x < 28) else (0, 0, 0, 1))
    ]
    jpeg = root / "glow-fixture.jpg"
    rgb.filepath_raw = str(jpeg)
    rgb.file_format = "JPEG"
    rgb.save()
    path = root / "glow-fixture.ozj"
    path.write_bytes(bytes(24) + jpeg.read_bytes())
    mats = {}
    additive = comparison.texture_material(path, root, mats, additive=True)
    opaque = comparison.texture_material(path, root, mats)
    assert additive != opaque and comparison.texture_material(path, root, mats, additive=True) == additive
    assert opaque.node_tree.nodes.get("Principled BSDF") is not None
    eyes = plane("Black/bright additive mask", -2, 2, 0.1, additive)

    def measurements(tag):
        filename = root / (tag + ".png")
        scene.render.filepath = str(filename)
        bpy.ops.render.render(write_still=True)
        if tag == "additive-overlay":
            comparison.retain_clear_additive_pixels(filename)
        image = bpy.data.images.load(str(filename))
        data = list(image.pixels)
        bpy.data.images.remove(image)
        return [data[i : i + 4] for x, y in [(32, 25), (32, 64), (96, 25), (96, 64)] for i in [4 * (y * 128 + x)]]

    eyes.hide_render = True
    base = measurements("no-overlay")
    eyes.hide_render = False
    mixed = measurements("additive-overlay")
    assert base[0][3] > 0.99 and base[2][3] < 0.01, base
    assert all(abs(a - b) < 0.025 for a, b in zip(mixed[0], base[0])), (
        "black shaded the blue rear surface",
        base,
        mixed,
    )
    assert mixed[1][0] > base[1][0] + 0.2 and abs(mixed[1][2] - base[1][2]) < 0.1, (base, mixed)
    assert mixed[2][3] < 0.02, ("black covered the transparent sky", mixed)
    assert mixed[3][0] > 0.2 and mixed[3][3] > 0.015, ("bright additive pixel was lost on clear background", mixed)


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="hd-comparison-format-test-") as temporary:
        root = Path(temporary)
        additive_pixels(root)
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
        plain = {"id": "format-smoke", "kind": "npc", "model": "NPC/WireFixture.bmd"}
        assert comparison.load_sample(root / "original", plain)[1][0][2] is False
        for invalid, reason in [([0], "visible RGB/OZJ"), ([1], "outside model")]:
            try:
                comparison.load_sample(root / "original", {**plain, "additive_meshes": {"model": invalid}})
            except ValueError as exc:
                assert reason in str(exc)
            else:
                raise AssertionError(f"invalid additive declaration {invalid} was accepted")
        rgb_mesh = dataclasses.replace(mesh, texture_name=b"glow-fixture.jpg".ljust(32, b"\0"))
        rgb_model = dataclasses.replace(model, meshes=[rgb_mesh, rgb_mesh])
        path = root / "original/Npc/GlowFixture.bmd"
        path.write_bytes(bmd.encode(rgb_model))
        (path.parent / "glow-fixture.ozj").write_bytes((root / "glow-fixture.ozj").read_bytes())
        glow = {**plain, "model": "NPC/GlowFixture.bmd", "additive_meshes": {"model": [1]}}
        assert [flag for _, _, flag in comparison.load_sample(root / "original", glow)[1]] == [False, True]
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
            {"id": "format-smoke", "kind": "npc", "model": "NPC/WireFixture.bmd"},
            out,
            root,
        )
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
            _verify_negative_captures(w, h, pixels)
    print(
        "PASS: Blender CPU comparison camera, two poses, additive RGB pixels, OZT/NPOT and positive/blank/shifted/bright RGBA evidence gates (format fixture only)"
    )


def _verify_negative_captures(w: int, h: int, pixels: list[float]) -> None:
    half = w // 2
    for negative in ("blank", "shift", "bright"):
        perturbed = _perturb_capture(w, h, pixels, negative, half)
        try:
            inspect_pair(w, h, perturbed, textured=True)
        except ValueError as exc:
            expected = {"blank": "Blank", "shift": "Silhouette drift", "bright": "Global color drift"}
            assert expected[negative] in str(exc), (negative, exc)
        else:
            raise AssertionError(f"{negative} capture was accepted")


def _perturb_capture(w: int, h: int, pixels: list[float], negative: str, half: int) -> list[float]:
    perturbed = list(pixels)
    for y in range(h):
        for x in range(half, w):
            pos = 4 * (y * w + x)
            if negative == "blank":
                perturbed[pos + 3] = 0.0
            elif negative == "shift":
                source = x - half // 5
                a = 4 * (y * w + source)
                perturbed[pos : pos + 4] = pixels[a : a + 4] if source >= half else [0.0] * 4
            else:
                perturbed[pos : pos + 3] = [1.0] * 3
    return perturbed


if __name__ == "__main__":
    main()
