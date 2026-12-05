"""Select content-aware brush profiles for the offline remodel worker.
Entry: role identifies a material region and shape computes its displacement.
sculpt_blender.py uses the returned values within an independently checked envelope.
UV landmarks use source BMD (top-left) coordinates and stay on authored islands.
The profile describes surface features, never a new rigid attachment or material.
"""

import math
from pathlib import Path

# center between eyes, eyes row, half cheek width, eye->mouth distance.
FACE_UV = {
    "skin_wizard_01": (0.750, 0.098, 0.075, 0.060),
    "skin_barbarian_01": (0.750, 0.098, 0.066, 0.065),
    "skin_special_01": (0.750, 0.098, 0.067, 0.065),
    "level_man02": (0.747, 0.098, 0.064, 0.065),
    "skin_warrior_01": (0.753, 0.104, 0.058, 0.061),
    "smith": (0.748, 0.102, 0.069, 0.063),
    "magic_shop01b": (0.176, 0.135, 0.071, 0.063),
    "skinclass301": (0.75, 0.10, 0.068, 0.060),
    "skinclass302": (0.75, 0.10, 0.068, 0.060),
    "skinclass303": (0.75, 0.099, 0.071, 0.062),
}
GAUSSIAN_TAIL_LIMIT = 15
HAIR_WORDS = ("hair", "fur", "feather", "mane")
METAL_WORDS = (
    "helm",
    "armor",
    "armour",
    "shield",
    "sword",
    "axe",
    "mace",
    "staff",
    "spear",
    "crossbow",
    "hammer",
    "blade",
)
CLOTH_WORDS = ("robe", "cloak", "cape", "cloth", "skirt", "mantle", "pant", "wing", "dress", "flag")
LEATHER_WORDS = ("boot", "glove", "belt", "leather", "bracer")
SKIN_WORDS = (
    "face",
    "head",
    "skin",
    "body",
    "bip",
    "arm",
    "thigh",
    "calf",
    "hand",
    "foot",
    "finger",
    "spine",
    "neck",
)


def role(model: str | Path, texture: str | Path, bone: str = "") -> str:
    path = Path(model)
    stem = path.stem.lower()
    t = Path(texture).stem.lower()
    b = bone.lower()
    if any(x in t for x in HAIR_WORDS):
        return "hair"
    if stem.startswith(("axe", "sword", "spear", "mace", "bow", "crossbow", "staff", "wand", "shield")):
        return "edge"
    if t in FACE_UV and ("head" in b or "helmclass" in stem):
        return "face"
    if ("head" in b or "face" in t) and not stem.startswith(("helmmale", "helmmonk", "helmelf")):
        return "face"
    if any(x in t for x in CLOTH_WORDS):
        return "cloth"
    if any(x in t for x in LEATHER_WORDS):
        return "leather"
    if any(x in t for x in METAL_WORDS) or (stem.startswith(("helm", "armor")) and "class" not in stem):
        return "plate"
    if ("class" in stem or path.parts[0].lower() in ("npc", "monster")) and any(x in b for x in SKIN_WORDS):
        if "finger" in b or "hand" in b:
            return "knuckle"
        if "upperarm" in b or "clavicle" in b:
            return "deltoid"
        if "forearm" in b:
            return "forearm"
        if "calf" in b or "thigh" in b:
            return "leg"
        if "spine" in b:
            return "torso"
        return "anatomy"
    if any(x in stem for x in CLOTH_WORDS):
        return "cloth"
    if any(x in stem for x in LEATHER_WORDS):
        return "leather"
    return "surface"


def g(x: float, y: float, spread_x: float, spread_y: float) -> float:
    distance_squared = (x / spread_x) ** 2 + (y / spread_y) ** 2
    return math.exp(-distance_squared) if distance_squared < GAUSSIAN_TAIL_LIMIT else 0.0


def face_height(x: float, y: float) -> float:
    if abs(x) > 1.6 or y < -0.9 or y > 2:
        return 0.0
    a = abs(x)
    nose = (
        0.86 * g(x, y - 0.42, 0.17, 0.53)
        + 0.85 * g(x, y - 0.61, 0.25, 0.18)
        + 0.33 * g(a - 0.19, y - 0.64, 0.13, 0.10)
    )
    eyes = -0.72 * g(a - 0.49, y, 0.23, 0.16) + 0.55 * g(a - 0.51, y + 0.19, 0.36, 0.13)
    lids = 0.19 * g(a - 0.48, y - 0.10, 0.27, 0.08)
    cheeks = 0.43 * g(a - 0.67, y - 0.54, 0.38, 0.37)
    lips = (
        0.32 * g(x, y - 0.95, 0.39, 0.074)
        + 0.27 * g(x, y - 1.12, 0.34, 0.085)
        - 0.25 * g(x, y - 1.026, 0.40, 0.052)
    )
    return (
        nose
        + eyes
        + lids
        + cheeks
        + lips
        + 0.36 * g(x, y - 1.48, 0.55, 0.22)
        + 0.28 * g(a - 1.13, y - 0.24, 0.13, 0.43)
    )


def landmarks(texture: str | Path) -> list[tuple[float, float]]:
    cfg = FACE_UV.get(Path(texture).stem.lower())
    if not cfg:
        return []
    cx, cy, rx, dy = cfg
    # Actual loops around both sockets, nasal bridge/ala, vermilion and ear rims.
    sites = [(0, -0.23), (0, 0.20), (0, 0.45), (0, 0.64), (-0.19, 0.65), (0.19, 0.65), (0, 1.44)]
    for sign in (-1, 1):
        sites.extend(
            (sign * (0.48 + 0.23 * math.cos(k * math.pi / 4)), 0.14 * math.sin(k * math.pi / 4)) for k in range(8)
        )
        sites.extend(
            (sign * (1.10 + 0.09 * math.cos(k * math.pi / 4)), 0.21 + 0.35 * math.sin(k * math.pi / 4))
            for k in range(8)
        )
    sites.extend((x, y) for x in (-0.30, -0.14, 0, 0.14, 0.30) for y in (0.95, 1.07))
    return [(cx + x * rx, cy + y * dy) for x, y in sites]


def shape(
    kind: str,
    tex: str,
    uv: tuple[float, float],
    xyz: tuple[float, float, float],
    front: float,
    tone: float,
    fine: float,
    bary_min: float,
) -> float:
    # x/y/z are signed bone-region envelope coordinates. All amplitudes below
    # are relative; caller caps displacement again against parent triangle altitude.
    x, y, z = xyz
    u, v = uv
    if kind == "face":
        cfg = FACE_UV.get(Path(tex).stem.lower())
        if cfg:
            cx, cy, rx, dy = cfg
            fx, fy = (u - cx) / rx, (v - cy) / dy
            if abs(fx) < 1.6 and -0.9 < fy < 2:
                return 0.042 * face_height(fx, fy)
            # Hair painted onto an opaque scalp, source-guided layered locks.
            if v < cy and front > 0.05:
                return 0.009 * (0.35 + 0.65 * math.sin((u * 12 + v * 3) * math.tau)) * (1 - tone)
        return 0.021 * front * face_height(x * 1.3, (0.3 - z) * 1.6) + 0.004 * fine
    if kind == "hair":
        return (
            0.018
            * (0.55 + 0.45 * math.sin((u * 8 + 2 * v + 1.6 * math.sin(v * 4)) * math.tau))
            * (0.5 + 0.5 * tone)
        )
    if kind == "knuckle":
        return 0.018 * (0.42 + 0.58 * math.cos(x * math.pi * 2.7)) * g(x, z - 0.12, 0.90, 0.48) + 0.002 * fine
    if kind == "deltoid":
        return 0.032 * (
            g(x + 0.18, z - 0.30, 0.72, 0.51)
            + 0.62 * g(x - 0.34, z + 0.31, 0.50, 0.49)
            - 0.24 * g(x, z, 0.18, 0.42)
        )
    if kind == "forearm":
        return 0.023 * (g(x + 0.23, z - 0.20, 0.51, 0.66) + 0.42 * g(x - 0.36, z + 0.24, 0.31, 0.61))
    if kind == "leg":
        return 0.027 * (
            g(x + 0.19, z - 0.33, 0.66, 0.38)
            + 0.57 * g(x - 0.27, z + 0.24, 0.43, 0.63)
            - 0.17 * g(x, z, 0.14, 0.65)
        )
    if kind == "torso":
        return 0.019 * (
            0.81 * g(abs(x) - 0.44, z - 0.40, 0.43, 0.35)
            + 0.34 * g(abs(x) - 0.24, z + 0.25, 0.25, 0.52)
            - 0.19 * g(x, z, 0.10, 0.63)
        )
    if kind == "anatomy":
        return (
            0.017
            * (
                g(x - 0.30, z - 0.30, 0.56, 0.48)
                + 0.65 * g(x + 0.35, z + 0.24, 0.61, 0.55)
                - 0.30 * g(x, z, 0.20, 0.68)
            )
            + 0.003 * fine
        )
    if kind == "edge":
        return 0.013 * (1 - math.exp(-max(0, bary_min) * 22)) * (0.35 + 0.65 * abs(fine)) + 0.005 * fine
    if kind == "plate":
        return 0.012 * (0.7 * math.tanh(fine * 2.0) + 0.3 * math.sin(math.pi * min(1, bary_min * 4)))
    if kind == "cloth":
        return 0.008 * (
            math.sin((u * 4 + 0.22 * math.sin(v * 8)) * math.tau) * (0.25 + 0.75 * abs(fine)) + 0.65 * fine
        )
    if kind == "leather":
        return 0.008 * (0.7 * fine + 0.3 * math.sin((v * 7 + 0.16 * math.sin(u * 6)) * math.tau))
    return 0.006 * (0.8 * fine + 0.2 * (tone - 0.5))
