#!/usr/bin/env python3
"""Capture paired Blender evidence from licensed original and remastered Data trees.
Entry: main stages a validated sample manifest for compare_blender.py.
resolve_path preserves filesystem spelling without guessing other Data routes.
inspect_pair measures equal RGBA viewports without resizing their silhouettes.
Pose, material, and texture settings must match before reporting visual drift.
"""

from __future__ import annotations

import argparse
from collections.abc import Sequence
import html
import json
from pathlib import Path, PurePosixPath
import re
import subprocess


def default_manifest() -> dict[str, list[dict[str, object]]]:
    def player(name, sex, class_index, idle, walk):
        return {
            "id": name,
            "kind": "player",
            "sex": sex,
            "skeleton": "Player/Player.bmd",
            "parts": {
                part.lower(): f"Player/{part}Class{class_index:02}.bmd"
                for part in ("Helm", "Armor", "Pant", "Glove", "Boot")
            },
            "rest": [idle, 0],
            "motion_action": walk,
        }

    def npc(name, filename):
        return {"id": name, "kind": "npc", "model": f"NPC/{filename}.bmd"}

    def monster(name, index, boss=False):
        return {
            "id": name,
            "kind": "monster",
            "model": f"Monster/Monster{index:02}.bmd",
            "motion_action": 3,
            "boss": boss,
        }

    return {
        "samples": [
            player("dark-wizard", "male", 1, 1, 15),
            player("dark-knight", "male", 2, 1, 15),
            player("fairy-elf", "female", 3, 2, 16),
            player("summoner", "female", 6, 3, 16),
            npc("smith", "Smith01"),
            npc("wizard", "Wizard01"),
            npc("storage", "Storage01"),
            monster("budge-dragon", 3),
            monster("lich", 5),
            monster("spider", 10),
            monster("ice-queen", 19, True),
            monster("red-dragon", 32, True),
        ]
    }


def relative_path(value: object, category: str | None = None, suffix: str | None = None) -> PurePosixPath:
    if not isinstance(value, str) or not value or "\\" in value or ":" in value:
        raise ValueError(f"Expected Data-relative path, got {value!r}")
    raw_parts = value.split("/")
    if any(part in ("", ".", "..") for part in raw_parts):
        raise ValueError(f"Expected Data-relative path, got {value!r}")
    path = PurePosixPath(value)
    if suffix and path.suffix.lower() != suffix:
        raise ValueError(f"Expected {suffix} file, got {value!r}")
    if category and (len(raw_parts) < 2 or raw_parts[0].casefold() != category):
        raise ValueError(f"Expected {category}/… path, got {value!r}")
    return path


def validate_manifest(data: object) -> list[dict[str, object]]:
    if not isinstance(data, dict) or not isinstance(data.get("samples"), list):
        raise ValueError("Manifest must contain a samples array")
    ids = set()
    model_keys = set()
    counts = {"male": 0, "female": 0, "npc": 0, "monster": 0, "boss": 0}
    for sample in data["samples"]:
        if not isinstance(sample, dict):
            raise ValueError("Each sample must be an object")
        name = sample.get("id")
        if not isinstance(name, str) or not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,60}", name) or name in ids:
            raise ValueError(f"Invalid or duplicate sample id: {name!r}")
        ids.add(name)
        kind = sample.get("kind")
        if kind == "player":
            sex = sample.get("sex")
            if sex not in ("male", "female"):
                raise ValueError(f"{name}: set player sex to male or female")
            relative_path(sample.get("skeleton"), "player", ".bmd")
            parts = sample.get("parts")
            if not isinstance(parts, dict) or set(parts) != {"helm", "armor", "pant", "glove", "boot"}:
                raise ValueError(f"{name}: specify helm, armor, pant, glove and boot models")
            files = tuple(sorted(str(relative_path(path, "player", ".bmd")).casefold() for path in parts.values()))
            if len(set(files)) != 5 or sample["skeleton"].casefold() in files:
                raise ValueError(f"{name}: supply five distinct parts separate from the shared skeleton")
            counts[sex] += 1
        elif kind in ("npc", "monster"):
            files = (str(relative_path(sample.get("model"), kind, ".bmd")).casefold(),)
            counts[kind] += 1
            counts["boss"] += kind == "monster" and sample.get("boss") is True
        else:
            raise ValueError(f"{name}: unknown sample kind: {kind!r}")
        additive = sample.get("additive_meshes", {})
        expected_parts = set(sample["parts"]) if kind == "player" else {"model"}
        if not isinstance(additive, dict) or not set(additive).issubset(expected_parts):
            raise ValueError(f"{name}: additive_meshes must map explicit parts to zero-based mesh slots")
        for part, slots in additive.items():
            if (
                not isinstance(slots, list)
                or not slots
                or any(type(slot) is not int or not 0 <= slot < 50 for slot in slots)
                or len(set(slots)) != len(slots)
            ):
                raise ValueError(f"{name}: invalid additive mesh slots for {part}")
        if files in model_keys:
            raise ValueError(f"{name}: duplicate model or set")
        model_keys.add(files)
        if "texture_dir" in sample:
            relative_path(sample["texture_dir"])
        for key in ("rest", "motion"):
            if key in sample and (
                not isinstance(sample[key], list)
                or len(sample[key]) != 2
                or any(type(i) is not int or i < 0 for i in sample[key])
            ):
                raise ValueError(f"{name}: {key} must be [action, keyframe]")
        if "motion_action" in sample and (type(sample["motion_action"]) is not int or sample["motion_action"] < 0):
            raise ValueError(f"{name}: motion_action must be a nonnegative action index")
    if counts["male"] < 1 or counts["female"] < 1 or counts["male"] + counts["female"] < 3:
        raise ValueError("Need at least three distinct assembled player sets including both male and female")
    if counts["npc"] < 3 or counts["monster"] < 5 or counts["boss"] < 1:
        raise ValueError("Need at least three NPCs and five monsters including at least one Boss")
    return data["samples"]


def resolve_path(root: Path, relative: str) -> Path:
    """Treat payload path components case-insensitively, never escape Data."""
    data_root = root.resolve(strict=True)
    current_path = data_root
    for part in relative_path(relative).parts:
        requested_name = part.casefold()
        matches = [entry for entry in current_path.iterdir() if entry.name.casefold() == requested_name]
        if len(matches) > 1:
            raise ValueError(f"Ambiguous case variants in {current_path}: {part}")
        if not matches:
            raise FileNotFoundError(f"Missing Data file: {relative} ({root})")
        current_path = matches[0].resolve(strict=True)
        if not current_path.is_relative_to(data_root):
            raise ValueError(f"Data path escapes the root: {relative}")
    return current_path


def find_texture(root: Path, directory: str, raw: bytes) -> Path | None:
    name = raw.split(b"\0", 1)[0].decode("utf-8")
    if name.startswith("hid"):
        return None
    p = relative_path(name.replace("\\", "/"))
    extension = {".jpg": ".ozj", ".jpeg": ".ozj", ".tga": ".ozt", ".ozj": ".ozj", ".ozt": ".ozt"}.get(
        p.suffix.lower()
    )
    if extension is None:
        raise ValueError(f"Unsupported BMD texture slot: {name!r}")
    return resolve_path(root, f"{directory}/{p.with_suffix(extension)}")


# Broad engineering tripwires, not aesthetic acceptance. Channels are normalized
# and luma uses Rec.709 RGB weights on the decoded display image.
SILHOUETTE_ALPHA_THRESHOLD = 0.125
REC709_WEIGHTS = (0.2126, 0.7152, 0.0722)
PREVIEW_LIMITS = {
    "minimum_coverage": 0.0005,
    "minimum_iou": 0.80,
    "maximum_relative_area_delta": 0.17,
    "maximum_centroid_delta_ratio": 0.065,
    "maximum_luma_delta": 0.095,
    "maximum_chroma_delta_l1": 0.15,
}


def inspect_pair(
    width: int,
    height: int,
    pixels: Sequence[float],
    *,
    textured: bool,
) -> dict[str, float | list[float] | None]:
    """Inspect equal viewport halves of one float RGBA image (no resampling)."""
    if width < 4 or width % 2 or height < 2 or len(pixels) != 4 * width * height:
        raise ValueError("Comparison requires two equal RGBA viewports")
    half = width // 2
    counts = [0, 0]
    both = 0
    centers = [[0, 0], [0, 0]]
    bounds = [[half, height, -1, -1] for _ in range(2)]
    rgb = [[0.0] * 3 for _ in range(2)]
    for y in range(height):
        both += _measure_viewport_row(y, width, half, pixels, counts, centers, bounds, rgb, textured=textured)
    coverage = [n / (half * height) for n in counts]
    if min(coverage) < PREVIEW_LIMITS["minimum_coverage"]:
        raise ValueError(f"Blank or near-blank capture (coverage {coverage})")
    union = sum(counts) - both
    iou = both / union
    area_delta = abs(counts[0] - counts[1]) / max(counts)
    if any(b[0] == 0 or b[1] == 0 or b[2] == half - 1 or b[3] == height - 1 for b in bounds):
        raise ValueError("Rendered silhouette touches the viewport edge (framing/clipping)")
    center_a, center_b = [(c[0] / n, c[1] / n) for c, n in zip(centers, counts)]
    scale = max(max(b[2] - b[0], b[3] - b[1]) for b in bounds)
    centroid_delta = ((center_a[0] - center_b[0]) ** 2 + (center_a[1] - center_b[1]) ** 2) ** 0.5 / max(1, scale)
    if (
        iou < PREVIEW_LIMITS["minimum_iou"]
        or area_delta > PREVIEW_LIMITS["maximum_relative_area_delta"]
        or centroid_delta > PREVIEW_LIMITS["maximum_centroid_delta_ratio"]
    ):
        raise ValueError(
            f"Silhouette drift (IoU {iou:.3f}, area Δ {area_delta:.3f}, centroid Δ {centroid_delta:.3f})"
        )
    result = {
        "coverage": [round(v, 5) for v in coverage],
        "silhouette_iou": round(iou, 5),
        "relative_area_delta": round(area_delta, 5),
        "centroid_delta_ratio": round(centroid_delta, 5),
    }
    if textured:
        lumas = [
            sum(weight * color / n for weight, color in zip(REC709_WEIGHTS, channels))
            for n, channels in zip(counts, rgb)
        ]
        luma_delta = abs(lumas[0] - lumas[1])
        # Chroma ratios on a very dark material are not a useful hue signal.
        chromas = [[color / max(1e-12, sum(channels)) for color in channels] for channels in rgb]
        chroma_delta = sum(abs(a - b) for a, b in zip(*chromas)) if min(lumas) >= 0.02 else None
        if luma_delta > PREVIEW_LIMITS["maximum_luma_delta"] or (
            chroma_delta is not None and chroma_delta > PREVIEW_LIMITS["maximum_chroma_delta_l1"]
        ):
            raise ValueError(f"Global color drift (luma Δ {luma_delta:.3f}, chroma Δ {chroma_delta})")
        result.update(
            luma_delta=round(luma_delta, 5),
            chroma_delta_l1=None if chroma_delta is None else round(chroma_delta, 5),
        )
    return result


def _measure_viewport_row(
    y: int,
    width: int,
    half: int,
    pixels: Sequence[float],
    counts: list[int],
    centers: list[list[int]],
    bounds: list[list[int]],
    rgb: list[list[float]],
    *,
    textured: bool,
) -> int:
    both = 0
    for x in range(half):
        base = 4 * (y * width + x)
        indices = (base, base + 4 * half)
        flags = tuple(pixels[index + 3] >= SILHOUETTE_ALPHA_THRESHOLD for index in indices)
        if not any(flags):
            continue
        both += flags[0] and flags[1]
        for side, (i, filled) in enumerate(zip(indices, flags)):
            if not filled:
                continue
            counts[side] += 1
            centers[side][0] += x
            centers[side][1] += y
            b = bounds[side]
            b[0], b[1] = min(b[0], x), min(b[1], y)
            b[2], b[3] = max(b[2], x), max(b[3], y)
            if textured:
                red, green, blue = pixels[i], pixels[i + 1], pixels[i + 2]
                rgb[side][0] += red
                rgb[side][1] += green
                rgb[side][2] += blue
    return both


def write_index(output: Path, records: Sequence[dict[str, object]], pilot: bool) -> None:
    title = "HD asset pilot evidence" if pilot else "Faithful HD asset comparison"
    sections = []
    for sample in records:
        evidence = []
        for frame in sample["files"]:
            filename = html.escape(frame["file"])
            view = html.escape(frame["view"])
            evidence.append(
                f'<figure><a href="{filename}"><img loading="lazy" src="{filename}" alt="{view}"></a>'
                f'<figcaption>{view}. Action {frame["action"]}, key {frame["keyframe"]}. '
                f'Silhouette IoU {frame["checks"]["silhouette_iou"]:.2%}.</figcaption>'
                '</figure>'
            )
        original_triangles, remastered_triangles = sample["triangles"]
        sample_id = html.escape(sample["id"])
        summary = f"Original {original_triangles:,} triangles; HD {remastered_triangles:,} triangles."
        sections.append(f"<section><h2>{sample_id}</h2><p>{summary}</p>" + "\n".join(evidence) + "</section>")
    (output / "index.html").write_text(
        f'<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">'
        f'<title>{title}</title><style>body{{background:#161a20;color:#eee;font:16px system-ui;margin:2em auto;'
        'max-width:1100px;padding:0 1em}figure{margin:1em 0}img{width:100%;height:auto}</style>'
        f'<h1>{title}</h1><p>Left: original. Right: remastered. Shared camera, pose, exposure and lighting. '
        'Blender asset preview, with simulation only for explicitly declared additive mesh slots. '
        'Not a screenshot of game effects, attachments or other native material mixing. '
        'Automated broad tolerances, not artistic approval.</p>' + "\n".join(sections) + "</html>\n",
        encoding="utf-8",
    )


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original", type=Path)
    parser.add_argument("--remastered", type=Path)
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--blender", default="blender")
    parser.add_argument("--threads", type=int, default=4)
    parser.add_argument("--only", metavar="SAMPLE", help="Run one named sample as a pilot, not full acceptance")
    parser.add_argument("--write-default-manifest", type=Path)
    args = parser.parse_args()
    if args.write_default_manifest:
        with args.write_default_manifest.open("x", encoding="utf-8") as out:
            json.dump(default_manifest(), out, indent=2)
            out.write("\n")
        return
    if not all((args.original, args.remastered, args.output)) or args.threads < 1:
        parser.error("supply --original, --remastered, --output and a positive --threads")
    try:
        manifest = json.loads(args.manifest.read_text(encoding="utf-8")) if args.manifest else default_manifest()
        samples = validate_manifest(manifest)
        if args.only:
            samples = [sample for sample in samples if sample["id"] == args.only]
            if not samples:
                raise ValueError(f"Unknown sample: {args.only}")
        original, remastered = args.original.resolve(strict=True), args.remastered.resolve(strict=True)
        output = args.output.resolve()
        if (
            original.is_relative_to(remastered)
            or remastered.is_relative_to(original)
            or output.is_relative_to(original)
            or output.is_relative_to(remastered)
        ):
            raise ValueError("Original, remastered and output must be separate directory trees")
        _validate_sample_sources((original, remastered), samples)
        output.mkdir(parents=True, exist_ok=False)
        payload = output / "run.json"
        payload.write_text(
            json.dumps(
                {
                    "original": str(original),
                    "remastered": str(remastered),
                    "pilot": bool(args.only),
                    "samples": samples,
                },
                indent=2,
            )
            + "\n",
            encoding="utf-8",
        )
        worker = Path(__file__).with_name("compare_blender.py").resolve()
        subprocess.run(
            [
                args.blender,
                "--background",
                "--factory-startup",
                "--threads",
                str(args.threads),
                "--python-exit-code",
                "1",
                "--python",
                str(worker),
                "--",
                str(payload),
            ],
            check=True,
        )
        records = json.loads((output / "comparison.json").read_text(encoding="utf-8"))
        if {item["id"] for item in records} != {item["id"] for item in samples}:
            raise ValueError("Blender did not complete every selected sample")
        write_index(output, records, bool(args.only))
        print(output / "index.html")
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Comparison failed: {exc}\n")


def _validate_sample_sources(roots: Sequence[Path], samples: Sequence[dict]) -> None:
    for root in roots:
        for sample in samples:
            _validate_model_paths(root, sample)


def _validate_model_paths(root: Path, sample: dict) -> None:
    files = [sample["model"]] if "model" in sample else [sample["skeleton"], *sample["parts"].values()]
    for name in files:
        if not resolve_path(root, name).is_file():
            raise ValueError(f"{name}: expected a model file")


if __name__ == "__main__":
    main()
