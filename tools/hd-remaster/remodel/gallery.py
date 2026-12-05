"""Render the real 7-class/3-town survey, and make inspectable full-resolution pairs."""

from __future__ import annotations
from collections.abc import Sequence

import argparse
import json
import math
import os
from pathlib import Path
import subprocess
import sys
from PIL import Image, ImageDraw, ImageFont
import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import bmd

CLASSES = ["Dark Wizard", "Dark Knight", "Fairy Elf", "Magic Gladiator", "Dark Lord", "Summoner", "Rage Fighter"]


def part(n: int, parts: Sequence[str] | None = None, pose: tuple[int, int] | None = None) -> dict:
    if pose is None:
        pose = ({3: 2, 6: 3}.get(n % 100, 1), 0)
    return {
        "id": f"hero-{n}",
        "skeleton": "Player/player.bmd",
        "parts": {
            k.lower(): f"Player/{k}Class{n:02}.bmd" for k in (parts or ("Helm", "Armor", "Pant", "Glove", "Boot"))
        },
        "pose": pose,
    }


def shots() -> list[dict]:
    s = []

    def add(name, title, assemblies, angle=15, elev=5):
        s.append(dict(id=name, title=title, assemblies=assemblies, azimuth=angle, elevation=elev))

    def single(name, p, pose=(0, 0)):
        return {"id": name, "model": p, "pose": pose}

    for i, title in enumerate(CLASSES, 1):
        add(f"class-{i:02}", title + " / starting outfit", [part(i)])
        add(f"tier3-{i:02}", title + " / third-stage outfit", [part(300 + i)], 30)

    # AngleMatrix(70,0,90), right-hand link 33 and translation (-20,5,40)
    # from ZzzCharacter::RenderLinkObject's general one-handed item branch.
    def equipped(key):
        matrix = bmd._euler_matrix(tuple(map(math.radians, (70, 0, 90))), (-20.0, 5.0, 40.0))
        a = single("starter-axe", "Item/Axe01.bmd")
        a["link"] = {"bone": 33, "skeleton": "Player/player.bmd", "pose": key, "matrix": [*matrix, (0, 0, 0, 1)]}
        return [part(2, pose=key), a]

    for ang, label in [(0, "front"), (45, "three-quarter"), (90, "profile")]:
        add("knight-head-" + label, "Dark Knight / head / " + label, [part(2, ["Helm"])], ang)
        add("knight-axe-" + label, "Starter character with hand axe / " + label, equipped([1, 0]), ang)
    add("knight-torso", "Lion tabard and belt / chest detail", [part(2, ["Armor"])], 0)
    add("starter-axe", "Starter axe / isolated detail", [single("axe", "Item/Axe01.bmd")], 45, 33)
    add("knight-walk", "Locomotion / shared rig A15 F3", equipped([15, 3]), 45)
    add("knight-attack", "One-handed strike / shared rig A39 F2", equipped([39, 2]), 45)
    add("knight-run", "Run / shared rig A26 F3", equipped([26, 3]), 25)
    add("knight-ride", "Riding pose (mount excluded) / shared rig A14 F2", equipped([14, 2]), 60)
    add("wizard-spell", "Dark Wizard / casting / shared rig A148 F3", [part(1, pose=(148, 3))], -35)
    for name, title, items, angle in [
        ("head-clay-front", "Dark Knight / untextured facial structure", [part(2, ["Helm"])], 0),
        ("head-clay-profile", "Dark Knight / untextured profile", [part(2, ["Helm"])], 90),
        ("axe-clay", "Axe / untextured bevel structure", [single("axe", "Item/Axe01.bmd")], 47),
    ]:
        add(name, title, items, angle)
        s[-1]["clay"] = True
    for name, title, file in [
        ("lorencia-smith", "Lorencia / blacksmith", "Smith01"),
        ("noria-merchant", "Noria / merchant", "ElfMerchant01"),
        ("devias-merchant", "Devias / merchant", "SnowMerchant01"),
    ]:
        for a, tag in [(0, "front"), (45, "three-quarter"), (90, "profile")]:
            add(name + "-" + tag, title + " / " + tag, [single(name, "NPC/" + file + ".bmd")], a)
    for name, no in [("ice-queen", 19), ("red-dragon", 32)]:
        add(name, name.replace("-", " ").title() + " / monster", [single(name, f"Monster/Monster{no:02}.bmd")], 30)
    return s


def plan(a: argparse.Namespace) -> dict:
    specs = shots()
    if a.only:
        specs = [s for s in specs if s["id"] in a.only]
    a.out.mkdir(parents=True, exist_ok=False)
    q = {
        "roots": {"original": str(a.original.resolve()), "rebuilt": str(a.rebuilt.resolve())},
        "output": str(a.out.resolve()),
        "size": [1920, 1080],
        "samples": a.samples,
        "threads": a.threads,
        "shots": specs,
    }
    cfg = a.out / "plan.json"
    cfg.write_text(json.dumps(q))
    with (a.out / "blender.log").open("w") as f:
        subprocess.run(
            [
                a.blender,
                "--background",
                "--factory-startup",
                "--threads",
                str(a.threads),
                "--python-exit-code",
                "1",
                "--python",
                str(HERE / "evidence_blender.py"),
                "--",
                str(cfg),
            ],
            check=True,
            stdout=f,
            stderr=subprocess.STDOUT,
        )
    return q


def publish(plan: dict, out: Path) -> list[dict]:
    raw = Path(plan["output"])
    out.mkdir(parents=True, exist_ok=True)
    records = []
    counts = json.loads((raw / "render-counts.json").read_text())
    try:
        font = ImageFont.truetype("DejaVuSans.ttf", 24)
    except OSError:
        font = ImageFont.load_default(size=24)
    for s in plan["shots"]:
        inputs = [Image.open(raw / f"{s['id']}-{side}.png").convert("RGBA") for side in ("original", "rebuilt")]
        if not all(im.size == (1920, 1080) for im in inputs):
            raise ValueError("expected two unscaled Full HD frames")
        m, n = (np.asarray(im.getchannel("A")) > 70 for im in inputs)
        union = (m | n).sum()
        if union < 250:
            raise ValueError("empty viewport " + s["id"])
        iou = float((m & n).sum() / union)
        if iou < 0.89:
            raise ValueError(f"paired silhouette mismatch: {s['id']} {iou}")
        canvas = Image.new("RGB", (3840, 1080), (34, 37, 43))
        draw = ImageDraw.Draw(canvas)
        for i, im in enumerate(inputs):
            canvas.paste(im, (1920 * i, 0), im)
            draw.rounded_rectangle((1920 * i + 20, 18, 1920 * i + 500, 66), 8, fill=(22, 25, 31))
            draw.text(
                (1920 * i + 35, 28),
                ("ORIGINAL" if i == 0 else "REBUILT") + "   /   " + str(counts[s["id"]][i]) + " tris",
                font=font,
                fill=(227, 231, 237),
            )
        path = out / (s["id"] + ".webp")
        canvas.save(path, format="WEBP", quality=92, method=4)
        records.append(
            {
                "id": s["id"],
                "title": s["title"],
                "file": path.name,
                "triangles": counts[s["id"]],
                "silhouette_iou": round(iou, 6),
                "source_frame": [1920, 1080],
                "result_frame": [1920, 1080],
                "azimuth": s["azimuth"],
                "elevation": s["elevation"],
                "actions": [v.get("pose", [0, 0]) for v in s["assemblies"]],
            }
        )
    (out / "gallery.json").write_text(json.dumps(records, indent=2) + "\n")
    return records


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for f in ("original", "rebuilt", "out", "publish"):
        p.add_argument("--" + f, type=Path, required=True)
    p.add_argument("--samples", type=int, default=8)
    p.add_argument("--threads", type=int, default=3)
    p.add_argument("--blender", default="blender")
    p.add_argument("--only", nargs="+")
    a = p.parse_args()
    publish(plan(a), a.publish)
