"""Real BMD::RenderMesh frames, separate from Blender and from the file-open probe."""

from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import bmd

CASES = [
    ("knight-face", "Player/HelmClass02.bmd", 0, 1, 0),
    ("knight-profile", "Player/HelmClass02.bmd", 90, 1, 0),
    ("lion-tabard", "Player/ArmorClass02.bmd", 0, 1, 0),
    ("starter-axe", "Item/Axe01.bmd", 45, 0, 0),
    ("lorencia-smith", "NPC/Smith01.bmd", 25, 0, 0),
    ("noria-merchant", "NPC/ElfMerchant01.bmd", 25, 0, 0),
    ("devias-merchant", "NPC/SnowMerchant01.bmd", 25, 0, 0),
    ("lord-helmet", "Player/HelmClass305.bmd", 20, 1, 0),
    ("elf-helmet", "Player/HelmClass303.bmd", 30, 2, 0),
    ("summoner-helmet", "Player/HelmClass306.bmd", 12, 3, 0),
    ("fighter-helmet", "Player/HelmClass307.bmd", 30, 1, 0),
    ("mage-casting", "Player/ArmorClass01.bmd", 35, 148, 3),
]


def execute(probe: Path, source: Path, install: Path, build: Path, out: Path) -> None:
    catalog = json.loads((build / "source.json").read_text())
    out.mkdir(parents=True, exist_ok=False)
    audit = []
    try:
        font = ImageFont.truetype("DejaVuSans.ttf", 24)
    except OSError:
        font = ImageFont.load_default()
    for name, rel, angle, act, key in CASES:
        rig = next(k for k in catalog if k.casefold() == "player/player.bmd") if rel.startswith("Player/") else rel
        projection = _camera_projection(source, rel, rig, angle, act, key)
        tex = _select_textures(catalog, rel)
        imgs = _capture_stock_and_overlay(probe, name, source, install, rel, rig, act, key, projection, tex)
        area, iou, mae = _write_contact_pair(imgs, out, name, font)
        audit.append(
            dict(
                id=name,
                path=rel,
                action=act,
                key=key,
                azimuth=angle,
                pixels=area,
                foreground_iou=round(float(iou), 6),
                rgb_mean_absolute_delta=round(float(mae), 4),
            )
        )
        print(name, "native BMD::RenderMesh PASS", round(iou, 5), round(mae, 2), flush=True)
    (out / "native-frames.json").write_text(json.dumps(audit, indent=2) + "\n")


def _camera_projection(source: Path, rel: str, rig: str, angle: float, act: int, key: int) -> np.ndarray:
    mod = bmd.load(source / rel)
    pose = bmd.pose(bmd.load(source / rig), act, key)
    points = np.array([bmd.transform_point(pose[v.node], v.position) for m in mod.meshes for v in m.vertices])
    a = math.radians(angle)
    elev = math.radians(11)
    right = np.array((math.cos(a), math.sin(a), 0))
    straight = np.array((math.sin(a) * math.cos(elev), -math.cos(a) * math.cos(elev), math.sin(elev)))
    up = np.cross(straight, right)
    basis = np.array((right, up, straight))
    view = points @ basis.T
    lo, hi = view.min(0), view.max(0)
    center = (lo + hi) * 0.5
    span = max((hi[0] - lo[0]) / (1920 / 1080), hi[1] - lo[1], 0.01) * 1.12
    scale = np.array((2 / (span * 1920 / 1080), 2 / span, -1 / max(hi[2] - lo[2], 1)))
    projection = np.eye(4)
    projection[:3, :3] = basis * scale[:, None]
    projection[:3, 3] = -center * scale
    return projection


def _select_textures(catalog: dict, rel: str) -> list[str | None]:
    tex = []
    for slot in catalog[rel]["slots"]:
        choices = [r["resolved"] for r in slot["routes"] if r.get("resolved")]
        if choices:
            tex.append(choices[0])
        elif all(not r.get("error") and not r.get("requested") for r in slot["routes"]):
            tex.append(None)
        else:
            raise ValueError("unresolved evidence material: " + rel + " / " + slot["name"])
    return tex


def _capture_stock_and_overlay(
    probe: Path,
    name: str,
    source: Path,
    install: Path,
    rel: str,
    rig: str,
    act: int,
    key: int,
    projection: np.ndarray,
    textures: list[str | None],
) -> list[Image.Image]:
    with tempfile.TemporaryDirectory(prefix="native-frame-") as td:
        imgs = []
        for mode, tree in (("stock", source), ("overlay", install)):
            dest = Path(td) / (mode + ".ppm")
            args = [
                str(probe.resolve()),
                mode,
                str(tree / rel),
                str(tree / rig),
                str(act),
                str(key),
                str(dest),
                *(format(float(x), ".9g") for x in projection.T.ravel()),
                *(str(tree / t) if t else "-" for t in textures),
            ]
            p = subprocess.run(
                args,
                cwd=td,
                env=dict(os.environ, SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1"),
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
            )
            if p.returncode:
                raise ValueError(f"{name} {mode} returned {p.returncode}: " + p.stdout[-550:])
            imgs.append(Image.open(dest).convert("RGB"))
    return imgs


def _write_contact_pair(
    imgs: list[Image.Image],
    out: Path,
    name: str,
    font: ImageFont.ImageFont | ImageFont.FreeTypeFont,
) -> tuple[int, float, float]:
    orig, hd = [np.asarray(im).astype(int) for im in imgs]
    masks = [np.max(np.abs(x - x[0, 0]), 2) > 4 for x in (orig, hd)]
    area = int(np.count_nonzero(masks[0] | masks[1]))
    if area < 15000:
        raise ValueError(f"native framebuffer empty on {name}: {area}")
    iou = np.count_nonzero(masks[0] & masks[1]) / area
    mae = np.abs(orig - hd).mean(2)[masks[0] | masks[1]].mean()
    if not (iou > 0.86 and mae > 0.12):
        raise ValueError(f"{name} unverified native difference (iou={iou}, mae={mae})")
    canvas = Image.new("RGB", (3840, 1080))
    draw = ImageDraw.Draw(canvas)
    for idx, im in enumerate(imgs):
        canvas.paste(im, (idx * 1920, 0))
        draw.rectangle((idx * 1920 + 16, 16, idx * 1920 + 544, 62), fill=(22, 25, 31))
        draw.text(
            (idx * 1920 + 28, 25),
            "MuMain / " + ("STOCK" if idx == 0 else "INSTALLED REBUILD"),
            font=font,
            fill=(230, 231, 235),
        )
    canvas.save(out / (name + ".webp"), "WEBP", quality=92, method=4)
    return area, iou, mae


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for f in ("probe", "source", "install", "build", "out"):
        p.add_argument("--" + f, type=Path, required=True)
    a = p.parse_args()
    execute(a.probe, a.source.resolve(), a.install.resolve(), a.build, a.out)
