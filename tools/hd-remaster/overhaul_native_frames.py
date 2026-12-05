"""Capture original/installed HD lossless images through the MuMain OpenGL path.

Studio subjects are not live map, login, inventory or battle scene recordings.
Original and HD share one verified camera/pose manifest and the same Data tree;
only the engine HD flag changes. Does not copy licensed asset binaries.
"""

from __future__ import annotations

from collections.abc import Callable, Sequence

import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
from dataclasses import dataclass
from functools import lru_cache
import hashlib
import json
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile

import numpy as np
from PIL import Image

import bmd
import materials
import textures


RESOLUTIONS = ((1920, 1080), (2560, 1440))
BG = np.array([34, 37, 43], dtype=np.int16)
MAX_STUDIO_MAE = 16.0
DOMAINS = ("Player", "NPC", "Item", "Monster")
PARTS = ("Helm", "Armor", "Pant", "Glove", "Boot")
CANONICAL = {
    "NPC": (
        "Smith01",
        "ElfMerchant01",
        "SnowMerchant01",
        "SnowSmith01",
        "ElfWizard01",
        "Breeder",
        "Wizard01",
        "Trader01",
        "Guard01",
    ),
    "Item": (
        "Sword01",
        "Sword02",
        "Sword03",
        "Sword12",
        "Axe01",
        "Axe06",
        "Bow01",
        "CrossBow01",
        "Staff01",
        "Shield01",
        "Shield09",
        "Wing01",
        "Jewel01",
    ),
    "Monster": (
        "Monster01",
        "Monster02",
        "Monster03",
        "Monster06",
        "Monster09",
        "Monster14",
        "Monster19",
        "Monster20",
        "Monster24",
        "Monster33",
        "Monster36",
        "Monster45",
        "Monster49",
        "Monster50",
        "Monster62",
    ),
}
GROUP_LABELS = {
    "Player": "player-modular-studio",
    "NPC": "npc-studio",
    "Item": "item-material-studio",
    "Monster": "monster-pose-studio",
}


@dataclass(frozen=True)
class Subject:
    key: str
    domain: str
    rig: str
    parts: tuple[tuple[str, tuple[str | None, ...]], ...]
    action: int
    frame: int
    azimuth: float
    elevation: float
    mode: str


def sha(raw: bytes) -> str:
    return hashlib.sha256(raw).hexdigest()


def pot(n: int) -> int:
    return 1 << (n - 1).bit_length()


def _mhd(data: Path, path: str) -> bytes | None:
    from overhaul_package import HEADER, route, validate_record

    key = route(path)
    record = data / "HDCache" / "Rebuilt-v2" / (key + ".mhd")
    if not record.is_file() or record.is_symlink():
        return None
    raw = record.read_bytes()
    originals = {key: data / path}
    if key.startswith("player/") and key.endswith(".bmd") and key != "player/player.bmd":
        rig = materials._Resolver(data).find("Player/Player.bmd")
        if not rig:
            raise ValueError("required original player rig is missing")
        originals["player/player.bmd"] = data / rig
    validate_record(key, raw, originals)
    return raw[HEADER.size :]


@lru_cache(maxsize=96)
def _model(path: Path) -> bmd.Model:
    return bmd.load(path)


def _slots(resolver: materials._Resolver, path: str, model: bmd.Model) -> tuple[str | None, ...]:
    group = path.split("/", 1)[0]
    stem = Path(path).stem.casefold()
    if group == "Item":
        primary, follow, map_context = "Item", None, None
        if re.fullmatch(r"sword[lr]?(33|34|35)", stem):
            primary = "Player"
        elif stem == "eventchaoscastle":
            primary = "NPC"
        elif stem == "lifestoneitem":
            primary = "Monster"
        elif stem in ("darkhorsehorn", "spiritbill"):
            primary, follow = "Skill", ("Item", "item-common-pass")
    else:
        primary, follow, map_context = materials._model_routes(path)
    slots = []
    for mesh in model.meshes:
        raw = materials._raw_name(mesh.texture_name)
        mode, rows = materials._read_slot(resolver, raw, "studio", primary, follow, map_context)
        if mode == "hidden-bitmap":
            slots.append(None)
            continue
        if mode == "empty-bitmap-unknown":
            # The fixture has no global BITMAP_UNKNOWN resource. Leave this
            # subject out rather than silently stripping a visible material.
            raise ValueError(f"requires global BITMAP_UNKNOWN: {path}")
        actual = next((row["resolved"] for row in rows if row.get("resolved")), None)
        if actual is None:
            raise ValueError(f"unresolved material {raw!r}: {path}")
        slots.append(actual)
    return tuple(slots)


def discover(
    data: Path, count: int, allow_stock: bool = False, art: dict[str, str] | None = None
) -> tuple[list[Subject], dict]:
    resolver = materials._Resolver(data)
    index: dict[str, dict[str, str]] = {}
    for group in DOMAINS:
        folder = data / group
        index[group] = (
            {
                p.stem.casefold(): p.relative_to(data).as_posix()
                for p in sorted(folder.glob("*"))
                if p.is_file() and p.suffix.lower() == ".bmd"
            }
            if folder.is_dir()
            else {}
        )
    player_rig = index["Player"].get("player")
    packed = data / "HDCache" / "Rebuilt-v2"
    available = {p.relative_to(packed).as_posix()[:-4] for p in packed.rglob("*.mhd") if p.is_file()}
    reject: dict[str, int] = {}
    grouped: dict[str, list[Subject]] = {d: [] for d in DOMAINS}

    def offer(key, domain, parts, mode, azimuth=24, action=0, frame=0):
        if any(p and p.casefold() == "item/sword03.bmd" for p in parts):
            return  # Quarantined after the native optical fidelity check.
        if not parts or not all(parts) or (domain == "Player" and not player_rig):
            reject["missing model/rig"] = reject.get("missing model/rig", 0) + 1
            return
        rig = player_rig if domain == "Player" else parts[0]
        try:
            src_rig = _model(data / rig)
            # Real MONSTER01_ATTACK1 as defined by MonsterAiConstants.h,
            # without claiming a live battle or fabricated spell effect.
            if (
                domain == "Monster"
                and Path(parts[0]).stem.casefold().startswith("monster")
                and len(src_rig.actions) > 3
                and src_rig.actions[3].key_count > 2
            ):
                action = 3
                frame = src_rig.actions[3].key_count // 2
                mode = "attack-pose"
            bmd.pose(src_rig, action, frame)
            slots = tuple((p, _slots(resolver, p, _model(data / p))) for p in parts)
            if not any(s for _, routes in slots for s in routes):
                raise ValueError("no visible textures")
        except (ValueError, OSError, UnicodeError):
            reject["invalid model/pose or unresolved material"] = (
                reject.get("invalid model/pose or unresolved material", 0) + 1
            )
            return
        refs = set(parts) | {s for _, routes in slots for s in routes if s}
        if not allow_stock and not any(p.lower() in available for p in refs):
            reject["no v2 asset on this subject"] = reject.get("no v2 asset on this subject", 0) + 1
            return
        grouped[domain].append(Subject(key, domain, rig, slots, action, frame, azimuth, 11.0, mode))

    _offer_player_roster(index["Player"], data, resolver, art, offer)
    for group in ("NPC", "Item", "Monster"):
        priority = [s.casefold() for s in CANONICAL[group]]
        ordered = list(dict.fromkeys(priority + list(index[group])))
        for stem in ordered:
            item = index[group].get(stem)
            if item:
                offer(f"{group.lower()}-{stem}", group, [item], "model", 32 if group == "Item" else 22)

    subjects = _choose_subjects(grouped, count, art)
    return subjects, {"skips": reject, "eligible_by_domain": {d: len(s) for d, s in grouped.items()}}


def _offer_player_roster(
    player_index: dict[str, str],
    data: Path,
    resolver: materials._Resolver,
    art: dict[str, str] | None,
    offer: Callable[..., None],
) -> None:
    # Prefer all seven complete classes and actual same-family armor sets
    # before choosing detail shots or later standalone pieces.
    classes = ["%02d" % k for k in range(1, 8)]
    for variant in classes:
        stop_action = {3: 2, 6: 3}.get(int(variant[-1]), 1)
        offer(
            f"player-class-{variant}-body",
            "Player",
            [player_index.get((p + "Class" + variant).casefold()) for p in PARTS],
            "full-body",
            20,
            stop_action,
        )
    for family in ("Male01", "Male29", "Male52", "Elf01", "Elf05"):
        offer(
            f"player-set-{family.lower()}",
            "Player",
            [player_index.get((p + family).casefold()) for p in PARTS],
            "matching-equipment-set",
            25,
            2 if family.startswith("Elf") else 1,
        )
    for variant in classes:
        stop_action = {3: 2, 6: 3}.get(int(variant[-1]), 1)
        offer(
            f"player-class-{variant}-head",
            "Player",
            [player_index.get(("HelmClass" + variant).casefold())],
            "head-detail",
            24,
            stop_action,
        )
    for variant in [f"30{k}" for k in range(1, 8)]:
        stop_action = {3: 2, 6: 3}.get(int(variant[-1]), 1)
        offer(
            f"player-class-{variant}-body",
            "Player",
            [player_index.get((p + "Class" + variant).casefold()) for p in PARTS],
            "alternate-full-body",
            20,
            stop_action,
        )
    for key in (
        "male01",
        "male16",
        "male21",
        "male29",
        "male40",
        "male52",
        "male74",
        "elf01",
        "elf05",
        "monk01",
        "monk04",
    ):
        offer(f"player-armor-{key}", "Player", [player_index.get(("Armor" + key).casefold())], "armor-detail", 24)
    if art:
        for stem, rel in player_index.items():
            if not stem.startswith(("armor", "helm")):
                continue
            try:
                routes = _slots(resolver, rel, _model(data / rel))
                if any(path in art for path in routes):
                    offer(f"player-art-detail-{stem}", "Player", [rel], "art-reference-focus", 25, 1)
            except (ValueError, OSError, UnicodeError):
                continue


def _choose_subjects(
    grouped: dict[str, list[Subject]],
    count: int,
    art: dict[str, str] | None,
) -> list[Subject]:
    # Distinct setup/model/pose subjects. Weight the player roster twice so
    # the normal run includes the seven assembled classes and detail studies.
    subjects = []
    used = set()
    uncovered = set(art or ())
    if uncovered:
        # Favor the few actual ImageGen inputs over deterministic bake-only
        # scenes, without counting the same setup twice under different labels.
        candidates = [s for group in DOMAINS for s in grouped[group]]
        while uncovered and len(subjects) < min(count, 20):

            def covered(subject):
                return uncovered & {p for _, routes in subject.parts for p in routes if p}

            candidate = max(
                candidates, key=lambda s: (len(covered(s)), s.mode == "art-reference-focus"), default=None
            )
            if not candidate or not covered(candidate):
                break
            uncovered -= covered(candidate)
            subjects.append(candidate)
            used.add(tuple(p for p, _ in candidate.parts))
            candidates.remove(candidate)
    next_index = {d: 0 for d in DOMAINS}
    schedule = ("Player", "NPC", "Item", "Monster", "Player")
    while len(subjects) < count:
        previous = sum(next_index.values())
        for group in schedule:
            i = next_index[group]
            if i >= len(grouped[group]):
                continue
            next_index[group] += 1
            candidate = grouped[group][i]
            model_key = tuple(p for p, _ in candidate.parts)
            if model_key in used:
                continue
            used.add(model_key)
            subjects.append(candidate)
            if len(subjects) >= count:
                break
        if previous == sum(next_index.values()):
            break
    return subjects


def projection(data: Path, subject: Subject) -> list[float]:
    pose = bmd.pose(_model(data / subject.rig), subject.action, subject.frame)
    points = np.array(
        [
            bmd.transform_point(pose[v.node], v.position)
            for name, _ in subject.parts
            for mesh in _model(data / name).meshes
            for v in mesh.vertices
        ]
    )
    a, e = map(math.radians, (subject.azimuth, subject.elevation))
    right = np.array((math.cos(a), math.sin(a), 0.0))
    straight = np.array((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e)))
    up = np.cross(straight, right)
    basis = np.array((right, up, straight))
    view = points @ basis.T
    lo, hi = view.min(0), view.max(0)
    center = (lo + hi) * 0.5
    span = max((hi[0] - lo[0]) / (16 / 9), hi[1] - lo[1], 0.01) * 1.17
    scale = np.array((2 / (span * 16 / 9), 2 / span, -1 / max(hi[2] - lo[2], 1)))
    result = np.eye(4)
    result[:3, :3] = basis * scale[:, None]
    result[:3, 3] = -center * scale
    return result.T.ravel().tolist()


def manifest(data: Path, subject: Subject) -> tuple[str, list[str]]:
    # UTF-8 paths, quote only backslash/double quote (matches std::quoted).
    arg = lambda x: json.dumps(str(x), ensure_ascii=False)
    lines = [
        f"{arg(data / subject.rig)} {subject.action:d} {subject.frame:d}",
        " ".join(format(x, ".9g") for x in projection(data, subject)),
        str(len(subject.parts)),
    ]
    textures_in_order = []
    for name, slots in subject.parts:
        lines.append(f"{arg(data / name)} {len(slots)}")
        for slot in slots:
            lines.append(arg(data / slot) if slot else '"-"')
            if slot:
                textures_in_order.append(slot)
    return "\n".join(lines) + "\n", textures_in_order


def _native(probe: Path, inputs: Path, output: Path, mode, kind, w, h):
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1")
    result = subprocess.run(
        [str(probe), mode, kind, str(inputs), str(output), str(w), str(h)],
        cwd=inputs.parent,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=90,
        check=False,
    )
    if result.returncode != 0:
        raise ValueError(f"MuMain {mode} returned {result.returncode}: {result.stdout[-1800:]}")
    rows, models = [], []
    gl = None
    for line in result.stdout.splitlines():
        if line.startswith("FRAME_TEXTURE "):
            _, idx, lw, lh, gw, gh, mip, wrap, alpha = line.split()
            rows.append(
                {
                    "id": int(idx),
                    "logical": [float(lw), float(lh)],
                    "gpu": [int(gw), int(gh)],
                    "mip_level_1_width": int(mip),
                    "wrap_s": int(wrap),
                    "components": int(alpha),
                }
            )
        elif line.startswith("FRAME_MODEL "):
            _, index, meshes, vertices, polygons = line.split()
            models.append(
                dict(index=int(index), meshes=int(meshes), vertices=int(vertices), polygons=int(polygons))
            )
        elif line.startswith("FRAME_GL "):
            gl = line.removeprefix("FRAME_GL ")
    with Image.open(output) as opened:
        if opened.size != (w, h) or opened.mode != "RGB":
            raise ValueError(f"unexpected framebuffer {opened.size} {opened.mode}")
        image = opened.copy()
    return image, rows, models, gl


def _image_metrics(stock: Image.Image, hd: Image.Image):
    a, b = np.asarray(stock).astype(np.int16), np.asarray(hd).astype(np.int16)
    ma = np.max(np.abs(a - BG), axis=2) > 4
    mb = np.max(np.abs(b - BG), axis=2) > 4
    area = np.count_nonzero(ma | mb)
    if area <= 0:
        return dict(non_background_pixels=0, foreground_iou=0.0, rgb_mae=0.0)
    return dict(
        non_background_pixels=int(area),
        foreground_iou=float(np.count_nonzero(ma & mb) / area),
        rgb_mae=float(np.abs(a - b)[ma | mb].mean()),
    )


def _expected(data: Path, slots: list[str]) -> list:
    values = []
    for rel in slots:
        overlay = _mhd(data, rel)
        if overlay is None:
            values.append(None)
            continue
        sz = textures._decode(overlay, Path(rel).suffix.lower()).size
        o = textures.decode(data / rel).size
        values.append(
            {
                "path": rel,
                "stock_expected_gpu": list(map(pot, o)),
                "hd_expected_gpu": list(map(pot, sz)),
                "payload_sha256": sha(overlay),
            }
        )
    return values


def capture(
    probe: Path,
    data: Path,
    out: Path,
    subject: Subject,
    sizes: Sequence[tuple[int, int]],
    allow_stock: bool = False,
    art: dict | None = None,
) -> dict:
    inputs, slots = manifest(data, subject)
    result = {
        "id": subject.key,
        "category": GROUP_LABELS[subject.domain],
        "view": subject.mode,
        "rig": subject.rig,
        "models": [p for p, _ in subject.parts],
        "action": subject.action,
        "frame": subject.frame,
        "azimuth": subject.azimuth,
        "elevation": subject.elevation,
        "shared_manifest_sha256": sha(inputs.encode()),
        "projection_matrix_col_major": projection(data, subject),
        "lighting": "neutral unit tint; no scene light changes",
        "resolutions": [],
    }
    expected = [None] * len(slots) if allow_stock else _expected(data, slots)
    result["verified_imagegen_materials"] = sorted(
        {e["path"] for e in expected if e and (art or {}).get(e["path"]) == e["payload_sha256"]}
    )
    expected_models = _expected_model_counts(data, subject, allow_stock=allow_stock)
    with tempfile.TemporaryDirectory(prefix="mu-hd-frame-") as work:
        td = Path(work)
        plan = td / "scene.txt"
        plan.write_text(inputs, encoding="utf-8")
        for w, h in sizes:
            images, reports, model_reports = [], [], []
            for mode in ("stock", "overlay"):
                temp = td / f"{mode}.ppm"
                image, report, model_report, renderer = _native(probe, plan, temp, mode, "studio", w, h)
                images.append(image)
                reports.append(report)
                model_reports.append(model_report)
            _verify_studio_uploads(subject, slots, reports, model_reports, expected, expected_models)
            frame = _publish_studio_resolution(out, subject, w, h, renderer, images, allow_stock=allow_stock)
            frame["packed_texture_gpu_checks"] = _verify_trace_fields(expected, reports)
            frame["packed_model_mesh_checks"] = _verify_trace_fields(expected_models, model_reports)
            result["resolutions"].append(frame)
    return result


def _expected_model_counts(data: Path, subject: Subject, *, allow_stock: bool) -> list[dict | None]:
    expected_models = []

    def model_counts(model):
        return dict(
            meshes=len(model.meshes),
            vertices=sum(len(m.vertices) for m in model.meshes),
            polygons=sum(len(m.faces) for m in model.meshes),
        )

    for path, _ in subject.parts:
        payload = None if allow_stock else _mhd(data, path)
        expected_models.append(
            dict(
                path=path,
                payload_sha256=sha(payload),
                stock=model_counts(_model(data / path)),
                overlay=model_counts(bmd.decode(payload)),
            )
            if payload
            else None
        )
    return expected_models


def _verify_studio_uploads(
    subject: Subject,
    slots: list,
    reports: list,
    model_reports: list,
    expected: list,
    expected_models: list,
) -> None:
    if len(reports[0]) != len(slots) or len(reports[1]) != len(slots):
        raise ValueError(f"{subject.key}: GPU slot trace incomplete")
    for stock, hd, expect in zip(*reports, expected):
        if expect and (
            stock["logical"] != hd["logical"]
            or stock["gpu"] != expect["stock_expected_gpu"]
            or hd["gpu"] != expect["hd_expected_gpu"]
        ):
            raise ValueError(
                f"{subject.key}: installed HD texture metadata differs from native upload: "
                f"{expect['path']} stock {stock} HD {hd}"
            )
    if any(len(r) != len(subject.parts) for r in model_reports):
        raise ValueError(f"{subject.key}: native model trace incomplete")
    for expected_model, original_mesh, rebuilt_mesh in zip(expected_models, *model_reports):
        if not expected_model:
            continue
        for stage, actual in (("stock", original_mesh), ("overlay", rebuilt_mesh)):
            if any(actual.get(k) != v for k, v in expected_model[stage].items()):
                raise ValueError(
                    f"{subject.key}: {stage} native model differs from validated bytes: "
                    f"{expected_model['path']}"
                )


def _verify_trace_fields(expected: list[dict | None], actual: list[list[dict]]) -> list[dict]:
    return [
        {**record, "actual_stock": stock, "actual_overlay": overlay}
        for record, stock, overlay in zip(expected, *actual)
        if record
    ]


def _publish_studio_resolution(
    out: Path,
    subject: Subject,
    w: int,
    h: int,
    renderer: str | None,
    images: list[Image.Image],
    *,
    allow_stock: bool,
) -> dict:
    changed_output: list[str] = []
    metrics = _image_metrics(*images)
    if not allow_stock and (
        metrics["non_background_pixels"] < w * h * 0.0075
        or metrics["foreground_iou"] < 0.86
        or not 0.06 < metrics["rgb_mae"] <= MAX_STUDIO_MAE
    ):
        raise ValueError(
            f"{subject.key}: A/B does not satisfy visibility/fidelity limits "
            f"(foreground IoU >= .86 and RGB MAE in (.06, {MAX_STUDIO_MAE:g}]): {metrics}"
        )
    resolution = f"{w}x{h}"
    for mode, image in zip(("stock", "overlay"), images):
        filename = f"{subject.key}--{resolution}--{mode}.png"
        image.save(out / filename, "PNG", compress_level=3)
        changed_output.append(filename)
    stock, overlay = changed_output
    return {
        "width": w,
        "height": h,
        "gl_renderer": renderer,
        **metrics,
        "stock_png": stock,
        "overlay_png": overlay,
        "stock_png_sha256": sha((out / stock).read_bytes()),
        "overlay_png_sha256": sha((out / overlay).read_bytes()),
    }


def texture_fixtures(probe: Path, out: Path) -> dict:
    """Synthetic public-safe test of real loader layout, mips, wrap and blend."""
    from overhaul_package import make_record

    configs = [
        ("ui", "Interface/ui.OZT", (13, 9)),
        ("tile", "World1/tile.OZT", (16, 16)),
        ("additive", "Effect/glow.OZJ", (32, 32)),
    ]
    results = {}
    out.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(prefix="mu-hd-fixture-") as work:
        td = Path(work)
        data = td / "Data"
        for role, rel, (w, h) in configs:
            src = data / rel
            src.parent.mkdir(parents=True, exist_ok=True)
            dst = data / "HDCache" / "Rebuilt-v2" / (rel.lower() + ".mhd")
            dst.parent.mkdir(parents=True, exist_ok=True)
            stock, hd = _fixture_images(role, w, h)
            ext = src.suffix.lower()
            stock_bytes = textures._encode(stock, bytes(24), ext)
            hd_bytes = textures._encode(hd, stock_bytes, ext)
            src.write_bytes(stock_bytes)
            dst.write_bytes(make_record(rel.lower(), stock_bytes, hd_bytes))
            plan = td / f"{role}.txt"
            plan.write_text(role + " " + json.dumps(str(src)) + "\n")
            images, rows = [], []
            for mode in ("stock", "overlay"):
                im, rr, _, renderer = _native(probe, plan, td / f"{role}-{mode}.ppm", mode, "fixture", 640, 360)
                im.save(out / f"{role}-{mode}.png")
                if len(rr) != 1:
                    raise ValueError(f"no GPU texture trace for {role}/{mode}")
                images.append(np.asarray(im).astype(np.int16))
                rows.append(rr[0])
            o, h = rows
            logical = list(map(pot, stock.size))
            physical = list(map(pot, hd.size))
            if not (o["logical"] == logical == h["logical"] and o["gpu"] == logical and h["gpu"] == physical):
                raise ValueError(f"{role}: logical vs physical GPU dimensions invalid: {rows}")
            if h["mip_level_1_width"] != (physical[0] // 2 if role == "tile" else 0):
                raise ValueError(f"{role}: wrong mipmap policy: {h}")
            if h["wrap_s"] != (0x2901 if role == "tile" else 0x812F):
                raise ValueError(f"{role}: wrong repeat/clamp policy: {h}")
            for row in rows:
                if row["components"] != (3 if role == "additive" else 4):
                    raise ValueError(f"{role}: real alpha semantic changed: {row}")
            extras = _fixture_pixel_invariants(role, images)
            results[role] = dict(renderer=renderer, stock=o, overlay=h, **extras)
    (out / "synthetic-fixtures.json").write_text(json.dumps(results, indent=2) + "\n")
    return results


def _fixture_images(role: str, w: int, h: int) -> tuple[Image.Image, Image.Image]:
    scale = 4
    if role == "ui":
        stock = Image.new("RGBA", (w, h), (196, 93, 16, 255))
        hd = Image.new("RGBA", (w * scale, h * scale), (196, 93, 16, 255))
        for x in range(0, hd.width, 4):
            for y in range(hd.height):
                hd.putpixel((x, y), (205, 95, 26, 255))
    elif role == "tile":

        def periodic_image(t):
            coord = np.arange(t) * (2 * np.pi / t)
            a, b = np.meshgrid(coord, coord)
            res = np.empty((t, t, 4), dtype=np.uint8)
            res[..., 0] = np.rint(133 + 31 * np.sin(a) + 44 * np.cos(b)).astype(np.uint8)
            res[..., 1] = np.rint(109 + 55 * np.cos(a)).astype(np.uint8)
            res[..., 2] = np.rint(116 + 57 * np.sin(b)).astype(np.uint8)
            res[..., 3] = 255
            return Image.fromarray(res, "RGBA")

        stock, hd = periodic_image(w), periodic_image(w * scale)
    else:
        # The bright regions cover complete JPEG blocks in the exact
        # source geometry; measured black interior must not add light.
        stock = Image.new("RGB", (w, h), (0, 0, 0))
        stock.paste((170, 16, 12), (8, 8, 16, 16))
        hd = Image.new("RGB", (w * scale, h * scale), (0, 0, 0))
        hd.paste((182, 20, 15), (8 * scale, 8 * scale, 16 * scale, 16 * scale))
    return stock, hd


def _fixture_pixel_invariants(role: str, images: list[np.ndarray]) -> dict:
    extras = {}
    if role == "ui":
        bounds = []
        for arr in images:
            changed = np.max(np.abs(arr - BG), axis=2) > 4
            y, x = np.nonzero(changed)
            bounds.append([int(x.min()), int(y.min()), int(x.max()) + 1, int(y.max()) + 1])
        if bounds[0] != bounds[1] or bounds[0] != [24, 16, 56, 48]:
            raise ValueError(f"RenderBitmap moved or resized: {bounds}")
        extras["native_widget_bounds"] = bounds
    elif role == "tile":
        a = images[1][:120, :160]
        periodic_x = int(np.abs(a - images[1][:120, 160:320]).max())
        periodic_y = int(np.abs(a - images[1][120:240, :160]).max())
        if max(periodic_x, periodic_y) > 1:
            raise ValueError(f"GPU GL_REPEAT differs across periods: {periodic_x}, {periodic_y}")
        extras["repeat_pixel_error_max_rgb"] = [periodic_x, periodic_y]
    else:
        black_regions = [(a[20:26, 28:34] - BG) for a in images]
        peaks = [int(np.abs(px).max()) for px in black_regions]
        if peaks != [0, 0] or not (images[1][46:50, 54:58, 0] > BG[0] + 50).any():
            raise ValueError(f"additive black pollutes framebuffer or glow absent: {peaks}")
        extras["framebuffer_black_background_delta"] = peaks
    return extras


def main() -> None:
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--probe", required=True, type=Path)
    cli.add_argument("--data", type=Path, help="One private Data tree with original files and installed Rebuilt-v2")
    cli.add_argument(
        "--out", type=Path, help="Must not exist; original and HD raw PNGs used without caption overlays"
    )
    cli.add_argument("--count", type=int, default=30, help="Number of eligible subjects to capture, default 30")
    cli.add_argument("--jobs", type=int, default=2, choices=range(1, 5))
    cli.add_argument(
        "--art-references",
        type=Path,
        help="Optional art-references.csv; prefer and label only SHA-matched generated textures",
    )
    cli.add_argument("--fixture", action="store_true", help="Run only asset-free native contract fixtures")
    cli.add_argument("--list", action="store_true", help="Inventory without running the renderer")
    cli.add_argument(
        "--allow-stock",
        action="store_true",
        help="Loader smoke mode; reports identical pairs, never counts them as evidence",
    )
    cli.add_argument("--smoke-size", action="store_true", help="Run only 640x360; not full acceptance")
    a = cli.parse_args()
    if not 1 <= a.count <= 100:
        cli.error("--count must be 1..100")
    a.probe = a.probe.resolve()
    if a.fixture:
        if a.out:
            print(json.dumps(texture_fixtures(a.probe, a.out.resolve()), indent=2))
        else:
            with tempfile.TemporaryDirectory(prefix="mu-hd-contract-") as temp:
                print(json.dumps(texture_fixtures(a.probe, Path(temp) / "evidence"), indent=2))
        return
    if not a.data or not a.out:
        cli.error("--data and --out are required for gallery mode")
    a.data, a.out = a.data.resolve(), a.out.resolve()
    sizes = [(640, 360)] if a.smoke_size else RESOLUTIONS
    art = {}
    if a.art_references:
        with a.art_references.open(newline="", encoding="utf-8-sig") as csvfile:
            art = {
                r["path"]: r["baked_output_sha256"]
                for r in csv.DictReader(csvfile)
                if r.get("status") == "accepted"
                and r.get("tool_provenance") == "OpenAI built-in ImageGen"
                and re.fullmatch(r"[a-f0-9]{64}", r.get("baked_output_sha256", ""))
            }
    pool_size = a.count if a.allow_stock or a.list else min(125, a.count + 25)
    subjects, inventory = discover(a.data, pool_size, a.allow_stock, art)
    if a.list:
        print(json.dumps({"inventory": inventory, "subjects": [s.key for s in subjects]}, indent=2))
        return
    a.out.mkdir(parents=True, exist_ok=False)
    report = dict(
        scope="MuMain OpenGL model studio, not live town/combat, inventory, or login",
        native_capture_binary_sha256=sha(a.probe.read_bytes()),
        requested=a.count,
        discovered=len(subjects),
        inventory=inventory,
        results=[],
        errors=[],
    )
    _capture_roster(a, subjects, sizes, art, report)
    report["unique_verified_imagegen_materials"] = sorted(
        {p for scene in report["results"] for p in scene["verified_imagegen_materials"]}
    )
    report["accepted_dual_resolution"] = len(report["results"]) if not (a.allow_stock or a.smoke_size) else 0
    (a.out / "native-frames.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    if len(report["results"]) != a.count:
        raise SystemExit(f"{len(report['results'])}/{a.count} subjects verified; see native-frames.json")


def _capture_roster(
    a: argparse.Namespace,
    subjects: list[Subject],
    sizes: Sequence[tuple[int, int]],
    art: dict,
    report: dict,
) -> None:
    candidates = iter(subjects)
    with ThreadPoolExecutor(a.jobs) as pool:
        while len(report["results"]) < a.count:
            pending = []
            for _ in range(min(a.jobs, a.count - len(report["results"]))):
                s = next(candidates, None)
                if s:
                    pending.append((s, pool.submit(capture, a.probe, a.data, a.out, s, sizes, a.allow_stock, art)))
            if not pending:
                break
            for subject, future in pending:
                try:
                    row = future.result()
                    report["results"].append(row)
                    print(f"{subject.key}: MuMain native {len(row['resolutions'])} resolutions", flush=True)
                except (OSError, ValueError, subprocess.SubprocessError) as exc:
                    report["errors"].append(dict(id=subject.key, error=str(exc)))
                    print(f"{subject.key}: {exc}", flush=True)


if __name__ == "__main__":
    main()
