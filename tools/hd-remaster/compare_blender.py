"""Internal Blender 4.3.2 CPU worker for compare.py."""

from __future__ import annotations
from collections.abc import Iterable, Sequence

from array import array
import hashlib
import json
import math
from pathlib import Path
import struct
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bmd
import bpy
from mathutils import Vector

from compare import PREVIEW_LIMITS, find_texture, inspect_pair, relative_path, resolve_path


def unpack_texture(path: Path) -> tuple[str, bytes]:
    content = path.read_bytes()
    if path.suffix.lower() == ".ozj":
        if content[24:26] != b"\xff\xd8":
            raise ValueError(f"{path}: not an OZJ-wrapped JPEG")
        return ".jpg", content[24:]
    if len(content) < 22:
        raise ValueError(f"{path}: truncated OZT header")
    width, height, bits, _ = struct.unpack_from("<HHBB", content, 16)
    size = width * height * 4
    if not width or not height or bits != 32 or len(content) < 22 + size:
        raise ValueError(f"{path}: incomplete 32-bit OZT pixel buffer")
    # Match OpenTga's raw BGRA interpretation even for nonstandard source headers.
    # Blender's TGA decoder needs a standard image type and alpha descriptor.
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, width, height, 32, 8)
    return ".tga", header + content[22 : 22 + size]


def load_sample(root: Path, sample: dict) -> tuple[bmd.Model, list[tuple[bmd.Mesh, Path, bool]]]:
    if "model" in sample:
        parts = {"model": bmd.load(resolve_path(root, sample["model"]))}
        skeleton = parts["model"]
        folder = str(relative_path(sample["model"]).parent)
    else:
        parts = {name: bmd.load(resolve_path(root, path)) for name, path in sample["parts"].items()}
        skeleton = bmd.load(resolve_path(root, sample["skeleton"]))
        folder = "Player"
    folder = sample.get("texture_dir", folder)
    meshes = []
    for name, model in parts.items():
        additive_slots = set(sample.get("additive_meshes", {}).get(name, ()))
        if any(slot >= len(model.meshes) for slot in additive_slots):
            raise ValueError(f"{sample['id']}: additive mesh slot outside {name}")
        for slot, mesh in enumerate(model.meshes):
            additive = slot in additive_slots
            texture = find_texture(root, folder, model.meshes[mesh.texture].texture_name) if mesh.faces else None
            if additive and (texture is None or texture.suffix.lower() != ".ozj"):
                raise ValueError(f"{sample['id']}: additive {name} slot {slot} must be a visible RGB/OZJ")
            if texture is not None:  # BITMAP_HIDE convention
                meshes.append((mesh, texture, additive))
    if not meshes:
        raise ValueError(f"{sample['id']}: no visible model faces")
    return skeleton, meshes


def revalidate_pair(
    sample: dict,
    original: tuple[bmd.Model, list[tuple[bmd.Mesh, Path, bool]]],
    remastered: tuple[bmd.Model, list[tuple[bmd.Mesh, Path, bool]]],
) -> None:
    if original[0].skeleton_bytes != remastered[0].skeleton_bytes:
        raise ValueError(f"{sample['id']}: source and target skeleton/action bytes differ")
    if len(original[1]) != len(remastered[1]):
        raise ValueError(f"{sample['id']}: visible mesh count differs")
    for (mesh_a, tex_a, blend_a), (mesh_b, tex_b, blend_b) in zip(original[1], remastered[1]):
        if mesh_a.texture != mesh_b.texture or mesh_a.texture_name != mesh_b.texture_name or blend_a != blend_b:
            raise ValueError(f"{sample['id']}: texture metadata differs")
        if tex_a.name.casefold() != tex_b.name.casefold():
            raise ValueError(f"{sample['id']}: resolved texture paths differ")


def probe_vertices(meshes: Iterable[tuple[bmd.Mesh, Path, bool]]) -> list[bmd.Vertex]:
    samples = []
    for mesh, *_ in meshes:
        indices = sorted({index for face in mesh.faces for index in face.vertices})
        stride = max(1, math.ceil(len(indices) / 256))
        samples.extend(mesh.vertices[index] for index in indices[::stride])
    return samples


def key_count(action: bmd.Action) -> int:
    return action.key_count


def choose_poses(
    sample: dict, source: tuple[bmd.Model, list[tuple[bmd.Mesh, Path, bool]]]
) -> dict[str, tuple[int, int]]:
    model, meshes = source
    vertices = probe_vertices(meshes)
    if not model.actions:
        raise ValueError(f"{sample['id']}: no skeleton animation; choose another representative sample")
    rest = tuple(sample.get("rest", (0, 0)))

    def coordinates(key):
        action, frame = key
        if action >= len(model.actions) or frame >= key_count(model.actions[action]):
            raise ValueError(f"{sample['id']}: invalid action/keyframe {key}")
        pose = bmd.pose(model, action, frame)
        coords = [Vector(bmd.transform_point(pose[vertex.node], vertex.position)) for vertex in vertices]
        # Ignore global root translation; it is not evidence of joint motion.
        center = sum(coords, Vector((0, 0, 0))) / len(coords)
        return [coord - center for coord in coords]

    reference = coordinates(rest)
    extent = max(p.length for p in reference)
    if extent <= 0:
        raise ValueError(f"{sample['id']}: representative positions have zero extent")

    def variation(a, b):
        # A translated or rigidly rotated model does not demonstrate a bent
        # joint. Compare pairwise distances (a few deterministic chords per
        # vertex) so either kind of root-only motion scores zero.
        n = len(a)
        offsets = sorted({1, max(1, n // 3), max(1, n // 2)})
        return sum(
            ((a[i] - a[(i + step) % n]).length - (b[i] - b[(i + step) % n]).length) ** 2
            for step in offsets
            for i in range(n)
        ) / (len(offsets) * n * extent * extent)

    if "motion" in sample:
        motion = tuple(sample["motion"])
        action, _ = motion
        baseline = coordinates((action, 0))
        displaced = coordinates(motion)
        if variation(reference, displaced) < 1e-6 or variation(baseline, displaced) < 1e-6:
            raise ValueError(f"{sample['id']}: selected motion key does not show animation")
    else:
        candidates = (sample["motion_action"],) if "motion_action" in sample else range(len(model.actions))
        scored = []
        for i in candidates:
            if i >= len(model.actions):
                raise ValueError(f"{sample['id']}: missing motion action {i}")
            keys = key_count(model.actions[i])
            if keys <= 1:
                continue
            baseline = coordinates((i, 0))
            step = max(1, math.ceil((keys - 1) / 32))
            for frame in sorted({*range(1, keys, step), keys - 1}):
                displaced = coordinates((i, frame))
                score = min(variation(reference, displaced), variation(baseline, displaced))
                scored.append((score, -i, -frame))
        if not scored:
            raise ValueError(f"{sample['id']}: no non-initial animation keys to compare")
        energy, action, frame = max(scored)
        if energy < 1e-6:
            raise ValueError(f"{sample['id']}: animation keys have no meaningful pose change")
        motion = (-action, -frame)
    return {"rest": rest, "motion": motion}


def texture_material(
    path: Path, unwrap_dir: Path, materials: dict, *, additive: bool = False
) -> bpy.types.Material:
    key = (path, additive)
    if key in materials:
        return materials[key]
    suffix, data = unpack_texture(path)
    digest = hashlib.sha256(data).hexdigest()
    unwrapped = unwrap_dir / (digest + suffix)
    if not unwrapped.exists():
        unwrapped.write_bytes(data)
    image = bpy.data.images.load(str(unwrapped), check_existing=True)
    image.alpha_mode = "STRAIGHT"
    image.colorspace_settings.name = "sRGB"
    material = bpy.data.materials.new(path.stem)
    material.use_nodes = True
    n, links = material.node_tree.nodes, material.node_tree.links
    tex = n.new("ShaderNodeTexImage")
    tex.image = image
    if not all(image.size):
        raise ValueError(f"{path}: Blender did not decode the wrapped texture")
    tex.interpolation = "Closest" if suffix == ".tga" else "Linear"
    tex.extension = "REPEAT"
    uv = n.new("ShaderNodeTexCoord")
    width, height = image.size
    padded = tuple(1 << (dim - 1).bit_length() for dim in (width, height))
    coords = uv.outputs["UV"]
    if padded != (width, height):
        # GL uploads a zero-filled POT backing store. Old polygons continue to
        # address that store, not the tight image; keep their UVs unchanged.
        def vector(op, value=None):
            node = n.new("ShaderNodeVectorMath")
            node.operation = op
            if value is not None:
                node.inputs[1].default_value = value
            return node

        shift = vector("ADD", (0.0, -1.0, 0.0))
        flip = vector("MULTIPLY", (1.0, -1.0, 1.0))
        repeat = vector("FRACTION")
        scale = vector("MULTIPLY", (padded[0] / width, -padded[1] / height, 1.0))
        unflip = vector("ADD", (0.0, 1.0, 0.0))
        for node in (shift, flip, repeat, scale, unflip):
            links.new(coords, node.inputs[0])
            coords = node.outputs["Vector"]
        tex.extension = "CLIP"
    links.new(coords, tex.inputs["Vector"])
    surface = n.get("Principled BSDF")
    if additive:
        # Match the emissive RGB overlay rather than treating its black texels
        # as opaque PBR. A transparent BSDF continues the existing view ray
        # and the emission closure adds the texture in linear render space.
        n.remove(surface)
        material.cycles.emission_sampling = "NONE"  # a screen blend, not a new scene light
        transparent = n.new("ShaderNodeBsdfTransparent")
        emission = n.new("ShaderNodeEmission")
        add = n.new("ShaderNodeAddShader")
        links.new(tex.outputs["Color"], emission.inputs["Color"])
        links.new(transparent.outputs[0], add.inputs[0])
        links.new(emission.outputs[0], add.inputs[1])
        links.new(add.outputs[0], n.get("Material Output").inputs["Surface"])
    else:
        surface.inputs["Roughness"].default_value = 0.72
        surface.inputs["Specular IOR Level"].default_value = 0.15
        links.new(tex.outputs["Color"], surface.inputs["Base Color"])
        if suffix == ".tga":
            links.new(tex.outputs["Alpha"], surface.inputs["Alpha"])
    materials[key] = material
    return material


def retain_clear_additive_pixels(path: Path) -> None:
    """Make camera emission survive PNG's ordinary straight-alpha display.

    Cycles adds RGB exactly while tracing through the material. In pixels
    without another surface, it writes that emission with alpha zero. PNG
    viewers hide it, so encode only those camera-emission pixels with the
    minimal alpha needed to preserve their contribution on a dark canvas.
    Opaque/partially covered scene colors remain the native Cycles result.
    """
    image = bpy.data.images.load(str(path), check_existing=False)
    try:
        width, height = image.size
        pixels = array("f", [0.0]) * (4 * width * height)
        image.pixels.foreach_get(pixels)
        changed = False
        for j in range(0, len(pixels), 4):
            if pixels[j + 3] != 0.0:
                continue
            scale = max(pixels[j], pixels[j + 1], pixels[j + 2])
            if scale <= 2 / 255:  # do not turn JPEG near-black ringing into coverage
                continue
            pixels[j] /= scale
            pixels[j + 1] /= scale
            pixels[j + 2] /= scale
            pixels[j + 3] = scale
            changed = True
        if changed:
            image.pixels.foreach_set(pixels)
            image.save()
    finally:
        bpy.data.images.remove(image)


def wire_material(size: float) -> bpy.types.Material:
    material = bpy.data.materials.new("Controlled wire comparison")
    material.use_nodes = True
    n, links = material.node_tree.nodes, material.node_tree.links
    wire = n.new("ShaderNodeWireframe")
    wire.inputs["Size"].default_value = size
    mix = n.new("ShaderNodeMixRGB")
    mix.inputs[1].default_value = (0.20, 0.27, 0.34, 1)
    mix.inputs[2].default_value = (0.015, 0.018, 0.024, 1)
    links.new(wire.outputs[0], mix.inputs[0])
    links.new(mix.outputs[0], n.get("Principled BSDF").inputs["Base Color"])
    return material


def instantiate(
    source: tuple[bmd.Model, list[tuple[bmd.Mesh, Path, bool]]],
    key: tuple[int, int],
    directory: Path,
    collection: bpy.types.Collection,
    materials: dict,
) -> list[bpy.types.Object]:
    model, meshes = source
    pose = bmd.pose(model, *key)
    objects = []
    for index, (source_mesh, texture, additive) in enumerate(meshes):
        # Export only vertices that are referenced by faces; some BMD arrays
        # contain unused padding far away from visible body geometry.
        indices = sorted({v for face in source_mesh.faces for v in face.vertices})
        positions = []
        for v in indices:
            vertex = source_mesh.vertices[v]
            positions.append(bmd.transform_point(pose[vertex.node], vertex.position))
        remap = {v: i for i, v in enumerate(indices)}
        mesh = bpy.data.meshes.new(f"slot-{index}")
        mesh.from_pydata(positions, [], [tuple(remap[v] for v in face.vertices) for face in source_mesh.faces])
        mesh.update()
        uvs = mesh.uv_layers.new(name="Native BMD UV")
        normals = []
        for face, polygon in zip(source_mesh.faces, mesh.polygons):
            polygon.use_smooth = True
            for loop_id, uv_id, normal_id in zip(polygon.loop_indices, face.uvs, face.normals):
                u, v = source_mesh.uvs[uv_id]
                uvs.data[loop_id].uv = (u, 1 - v)
                normal = source_mesh.normals[normal_id]
                normals.append(bmd.transform_normal(pose[normal.node], normal.normal))
        mesh.normals_split_custom_set(normals)
        mesh.materials.append(texture_material(texture, directory, materials, additive=additive))
        obj = bpy.data.objects.new(mesh.name, mesh)
        if additive:
            obj.visible_diffuse = obj.visible_glossy = obj.visible_shadow = False
            obj.visible_transmission = obj.visible_volume_scatter = False
        collection.objects.link(obj)
        objects.append(obj)
    return objects


def configure(scene: bpy.types.Scene) -> None:
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = False  # Preserve fine detail; Debian Blender has no OIDN.
    scene.render.resolution_x = 1920
    scene.render.resolution_y = 1080
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.film_transparent = True
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.0
    scene.view_settings.gamma = 1.0
    world = bpy.data.worlds.new("Neutral inspection backdrop")
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    bg.inputs[0].default_value = (0.17, 0.18, 0.2, 1)
    bg.inputs[1].default_value = 0.6
    scene.world = world


def studio(scene: bpy.types.Scene, poses: Sequence) -> float:
    # Frame from the combined original+HD bounds of both poses and use the same
    # orthographic view for every image of this sample.
    direction = Vector((0.7, -1.5, 0.8)).normalized()
    rotation = (-direction).to_track_quat("-Z", "Y")
    right = rotation @ Vector((1, 0, 0))
    up = rotation @ Vector((0, 1, 0))
    all_bounds = [
        obj.matrix_world @ Vector(v)
        for groups in poses.values()
        for group in groups
        for obj in group
        for v in obj.bound_box
    ]
    components = [tuple(v.dot(axis) for axis in (right, up, direction)) for v in all_bounds]
    lo = [min(p[i] for p in components) for i in range(3)]
    hi = [max(p[i] for p in components) for i in range(3)]
    center = sum((axis * ((lo[i] + hi[i]) * 0.5) for i, axis in enumerate((right, up, direction))), Vector())
    size = max(hi[0] - lo[0], (hi[1] - lo[1]) * 1920 / 1080 / 2.1, 1e-3)
    span = max(hi[i] - lo[i] for i in range(3))
    cam_data = bpy.data.cameras.new("Fixed pair view")
    cam = bpy.data.objects.new("Fixed pair view", cam_data)
    scene.collection.objects.link(cam)
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 2.35 * size
    cam.data.clip_start = max(span * 1e-4, 1e-7)
    cam.data.clip_end = max(span * 12, 1)
    cam.location = center + direction * span * 4
    cam.rotation_mode = "QUATERNION"
    cam.rotation_quaternion = rotation
    scene.camera = cam

    for i, offset in enumerate((Vector((-0.48, -0.7, 1.0)), Vector((0.75, 0.25, 0.55)))):
        lamp = bpy.data.lights.new(f"Studio sun {i}", "SUN")
        lamp.energy = (2.0, 0.6)[i]
        lamp.angle = 0.25
        obj = bpy.data.objects.new(lamp.name, lamp)
        scene.collection.objects.link(obj)
        obj.rotation_euler = (-offset).to_track_quat("-Z", "Y").to_euler()
    shift = right * (cam.data.ortho_scale / 4)
    for groups in poses.values():
        for local, offset in zip(groups, (-shift, shift)):
            for obj in local:
                obj.location += offset
    return span


def clear() -> None:
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for collection in list(bpy.data.collections):
        bpy.data.collections.remove(collection, do_unlink=True)
    for data in (
        bpy.data.meshes,
        bpy.data.materials,
        bpy.data.images,
        bpy.data.cameras,
        bpy.data.lights,
        bpy.data.worlds,
    ):
        for entry in list(data):
            if entry.users == 0:
                data.remove(entry)


def render_sample(config: dict, sample: dict, out: Path, unpack_dir: Path) -> dict:
    originals = load_sample(Path(config["original"]), sample)
    hd = load_sample(Path(config["remastered"]), sample)
    revalidate_pair(sample, originals, hd)
    has_additive = any(additive for _, _, additive in originals[1])
    keys = choose_poses(sample, originals)
    clear()
    scene = bpy.context.scene
    configure(scene)
    materials = {}
    poses = {}
    records = []
    collections = {}
    for name, key in keys.items():
        collection = bpy.data.collections.new(name)
        scene.collection.children.link(collection)
        collections[name] = collection
        poses[name] = tuple(
            instantiate(source, key, unpack_dir, collection, materials) for source in (originals, hd)
        )
    bpy.context.view_layer.update()
    span = studio(scene, poses)
    wire = wire_material(max(span, 1e-3) * 0.00045)
    for name, key in keys.items():
        for other, collection in collections.items():
            collection.hide_render = other != name
        for style in ("textured", "wire"):
            scene.view_layers[0].material_override = wire if style == "wire" else None
            filename = f"{sample['id']}-{name}-{style}.png"
            scene.render.filepath = str(out / filename)
            bpy.ops.render.render(write_still=True)
            if not (out / filename).is_file():
                raise RuntimeError(f"Failed to render {filename}")
            if has_additive and style == "textured":
                retain_clear_additive_pixels(out / filename)
            image = bpy.data.images.load(str(out / filename))
            try:
                w, h = image.size
                pixels = array("f", [0.0]) * (4 * w * h)
                image.pixels.foreach_get(pixels)
                checks = inspect_pair(w, h, pixels, textured=style == "textured")
            except ValueError as exc:
                (out / "comparison-failure.json").write_text(
                    json.dumps(
                        {
                            "file": filename,
                            "view": f"{name}/{style}",
                            "action": key[0],
                            "keyframe": key[1],
                            "reason": str(exc),
                        },
                        indent=2,
                    )
                    + "\n",
                    encoding="utf-8",
                )
                raise ValueError(f"{filename}: {exc}") from exc
            finally:
                bpy.data.images.remove(image)
            records.append(
                {
                    "file": filename,
                    "view": f"{name}/{style}",
                    "action": key[0],
                    "keyframe": key[1],
                    "checks": checks,
                }
            )
    scene.view_layers[0].material_override = None
    scene.world = None
    return {
        "id": sample["id"],
        "kind": sample["kind"],
        "files": records,
        "triangles": [sum(len(mesh.faces) for mesh, *_ in side[1]) for side in (originals, hd)],
    }


def main() -> None:
    payload = Path(sys.argv[sys.argv.index("--") + 1]).resolve(strict=True)
    config = json.loads(payload.read_text(encoding="utf-8"))
    output = payload.parent
    (output / "thresholds.json").write_text(json.dumps(PREVIEW_LIMITS, indent=2) + "\n", encoding="utf-8")
    with tempfile.TemporaryDirectory(dir=output, prefix=".unpack-") as temp:
        unpack_dir = Path(temp)
        records = [render_sample(config, sample, output, unpack_dir) for sample in config["samples"]]
    (output / "comparison.json").write_text(json.dumps(records, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
