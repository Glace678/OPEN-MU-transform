"""Inventory original BMD meshes, material routes and companion tables.
Entry: scan records source data used later by the Blender and texture workers.
The BMD header determines the format, not the filename alone.
Texture resolution follows original routes; unrecognized candidates are recorded.
Paths and source checksums tie the catalog back to one licensed Data tree.
"""

from __future__ import annotations
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import bmd, materials

GROUPS = {"player", "npc", "item", "monster"}
DATA_TABLES = {"item/item.bmd", "item/itemtest.bmd"}


def sha(raw: bytes) -> str:
    return hashlib.sha256(raw).hexdigest()


def weapon_family(stem: str) -> str | None:
    """Special names are native ZzzOpenData::OpenItemModels/GlobalEnums_3 assignments.
    In particular the gambling *x01 token models are helper items, not their weapons.
    """
    s = stem.lower()
    named = {
        "crosssheild": "shield",
        "cw_mace": "scepter",
        "hdk_mace": "scepter",
        "gamblebow": "bow",
        "gamble_wand": "staff",
        "gamble_stick": "staff",
        "gamble_scyder01": "spear",
        "gamble_safter01": "scepter",
        "mace_18": "scepter",
    }
    if s in named:
        return named[s]
    if re.fullmatch(r"mace(09|10|11|12|13)", s):
        return "scepter"
    special = re.fullmatch(r"(?:cw|hdk)_(sword|bow|staff)(?:2|_old)?", s)
    if special:
        return special[1]
    regular = re.match(r"(crossbow|sword|spear|staff|wand|axe|mace|bow|shield)", s)
    return regular[1] if regular else None


def _model_kind(rel, meshes):
    p = Path(rel)
    s = p.stem.lower()
    group = p.parts[0].lower()
    if not meshes:
        return "skeleton-only"
    if group == "npc" and re.fullmatch(r"(?:man|female|girl)(?:head|upper|lower|boots|gloves)\d+", s):
        return "modular-npc"
    if group == "npc":
        return "npc"
    if group == "monster":
        return "monster"
    if group == "item":
        if s.startswith(("wing", "cape", "cloak")):
            return "wings-cape"
        if weapon_family(s):
            return "weapon-shield"
        return "item-other"
    if "class" in s or s.startswith(("face", "hair")):
        return "class-body-head"
    return "wings-cape" if any(x in s for x in ("wing", "cape", "robe")) else "wearable"


def classify_header(rel: str, raw: bytes) -> str:
    if raw[:3] == b"BMD":
        return "model"
    # Same non-model data-table magic as these two named client companions.
    if rel.lower() in DATA_TABLES and raw[:4] == bytes.fromhex("39661352"):
        return "item-table"
    raise ValueError("file is not a BMD model or a recognized companion table")


def model_header(raw: bytes) -> tuple[bytes, int, int, int]:
    version = raw[3]
    payload = raw[4:] if version == 10 else None
    if version == 12 and len(raw) >= 8:
        n = struct.unpack_from("<i", raw, 4)[0]
        if n >= 38 and n <= len(raw) - 8:
            payload = bmd._crypt(raw[8 : 8 + n], False)
    if payload is None or len(payload) < 38:
        raise ValueError("unsupported/truncated BMD")
    return bmd.MODEL_HEAD.unpack_from(payload)


def scan(root: Path) -> dict[str, dict[str, object]]:
    root = Path(root).resolve()
    resolver = materials._Resolver(root)
    files = {}
    aliases = set()
    for group in sorted(root.iterdir()):
        if group.name.casefold() not in GROUPS:
            continue
        if group.is_symlink() or not group.is_dir():
            raise ValueError("unsafe domain: " + str(group))
        for f in sorted(group.rglob("*")):
            if f.is_symlink():
                raise ValueError("refusing symlink: " + str(f))
            if not f.is_file():
                continue
            rel = f.relative_to(root).as_posix()
            materials._parts(rel)
            if rel.casefold() in aliases:
                raise ValueError("case collision: " + rel)
            aliases.add(rel.casefold())
            files[rel] = _catalog_entry(root, group, f, rel, resolver)
    if not files:
        raise ValueError("no assets under any requested domain")
    return files


def _catalog_entry(
    root: Path,
    group: Path,
    f: Path,
    rel: str,
    resolver: materials._Resolver,
) -> dict[str, object]:
    raw = f.read_bytes()
    ext = f.suffix.lower()
    row = {"sha256": sha(raw), "bytes": len(raw), "kind": "companion"}
    if ext in (".ozj", ".ozt"):
        row["kind"] = "texture"
        return row
    if ext != ".bmd":
        return row
    if classify_header(rel, raw) == "item-table":
        row["kind"] = "item-table"
        return row
    try:
        m = bmd.decode(raw)
    except bmd.BMDError as exc:
        name, nm, nb, na = model_header(raw)
        if nm != 0:
            raise
        row.update(kind="skeleton-source-exception", bones=nb, actions=na, reason=str(exc))
        return row
    row.update(
        kind=_model_kind(rel, m.meshes),
        bones=len(m.bones),
        actions=len(m.actions),
        frames=sum(a.key_count for a in m.actions),
        skeleton=sha(m.skeleton_bytes),
        slots=[],
    )
    primary, follow, world = _texture_routes(root, group, f, rel)
    row["slots"] = _catalog_slots(rel, m, resolver, primary, follow, world)
    return row


def _texture_routes(
    root: Path,
    group: Path,
    f: Path,
    rel: str,
) -> tuple[str, tuple[str, str] | None, str | None]:
    if group.name.casefold() == "item" or re.fullmatch(
        r"player/luckyitem/[0-9]+", f.parent.relative_to(root).as_posix(), re.I
    ):
        primary, follow, world = f.parent.relative_to(root).as_posix(), None, None
    else:
        primary, follow, world = materials._model_routes(rel)
    # Model and image roots need not agree. These are exact native
    # calls in ZzzOpenData::OpenItemTextures / MonkSystem::OpenItemTexture.
    stem = f.stem.lower()
    if group.name.lower() == "item" and f.parent == group:
        if re.fullmatch(r"sword[lr]?(33|34|35)", stem):
            primary = "Player"
        if stem == "eventchaoscastle":
            primary = "NPC"
        if stem == "lifestoneitem":
            primary = "Monster"
        if stem in ("darkhorsehorn", "spiritbill"):
            primary, follow = "Skill", ("Item", "item-common-pass")
    return primary, follow, world


def _catalog_slots(
    rel: str,
    model: bmd.Model,
    resolver: materials._Resolver,
    primary: str,
    follow: tuple[str, str] | None,
    world: str | None,
) -> list[dict]:
    slots = []
    for i, mesh in enumerate(model.meshes):
        rawname = materials._raw_name(mesh.texture_name)
        routes = []
        variants = (
            materials._xmassanta_names(mesh.texture_name)
            if rel.lower() == "npc/xmassanta.bmd" and i == 0
            else (("initial", rawname),)
        )
        for ctx, name in variants:
            try:
                _, rs = materials._read_slot(resolver, name, ctx, primary, follow, world)
            except (ValueError, UnicodeError) as exc:
                rs = [{"context": ctx, "error": str(exc)}]
            # A name-only fallback is conditional on what is already
            # registered, not a license to pick an unrelated same-name image.
            for route in (row for row in rs if "error" in row and row.get("requested")):
                route["fallback"] = "client may reuse an already loaded basename; not proven here"
            routes.extend(rs)
        slots.append(
            {
                "name": rawname.decode("utf8", errors="replace"),
                "routes": routes,
                "texture_index": mesh.texture,
                "vertices": len(mesh.vertices),
                "triangles": sum(len(f.vertices) - 2 for f in mesh.faces),
            }
        )
    return slots
