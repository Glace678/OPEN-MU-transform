"""Resolve material references from checked-in MuMain dispatch, not a tree search.
Entry: audit walks explicit BMD model paths and reports their material routes.
bmd supplies original mesh and texture slots; the client dispatch defines fallback.
Match asset spellings and case collisions before loading any model.
Missing required routes fail while optional inactive variants remain recorded.
"""

from __future__ import annotations

from pathlib import Path, PurePosixPath
from collections import defaultdict

import bmd

GROUPS = {"player", "monster", "npc"}
SUFFIXES = {".jpg": ".OZJ", ".tga": ".OZT"}
# ZzzOpenData.cpp::OpenPlayerTextures runs these literal LoadBitmap calls
# before loading Player costume slots. Only known exact basenames qualify
# for its fallback; arbitrary globally cached references are intentionally not guessed.
PLAYER_PRELOADED = {
    "hair_r.jpg": "Player",
    "robe01.jpg": "Player",
    "robe02.jpg": "Player",
    "robe03.tga": "Player",
    "darklordrobe.tga": "Player",
    "msword03.tga": "Item",
    "dl_redwings02.tga": "Item",
    "dl_redwings03.tga": "Item",
}
MULTIMAP = {
    "monster71": ("NPC", "chaos-castle"),
    "monster72": ("NPC", "chaos-castle"),
    "monster73": ("NPC", "chaos-castle"),
    "monster75": ("Object31", "battle-castle"),
}
NPC_NATIVE_NESTED = {
    ("cherryblossom", "cherry_blossom"): "NPC/cherryblossom",
    ("cherryblossom", "sakuratree"): "NPC/cherryblossom",
    ("luckyitem", "npc_burial"): "NPC/LuckyItem",
}


class MaterialError(ValueError):
    def __init__(self, errors, references=None):
        self.errors = list(errors)
        self.references = {} if references is None else references
        super().__init__("\n".join(self.errors))


def _assert(ok, message):
    if not ok:
        raise ValueError(message)


def _parts(value):
    text = value.replace("\\", "/")
    parts = text.split("/")
    _assert(
        all(
            s and s not in (".", "..") and s == s.rstrip(" .") and not any(ord(c) < 32 or c in ':*?"<>|' for c in s)
            for s in parts
        ),
        f"unsafe asset path {value!r}",
    )
    return parts


class _Resolver:
    def __init__(self, root):
        self.root = Path(root)
        _assert(self.root.is_dir() and not self.root.is_symlink(), f"invalid Data root: {self.root}")
        self.cache = {}

    def find(self, requested):
        current = self.root
        parts = _parts(requested)
        for index, component in enumerate(parts):
            if current not in self.cache:
                listing = defaultdict(list)
                for child in current.iterdir():
                    listing[child.name.casefold()].append(child)
                self.cache[current] = listing
            matches = self.cache[current].get(component.casefold(), [])
            if len(matches) > 1:
                names = ", ".join(sorted(x.name for x in matches))
                raise ValueError(f"case collision for {requested}: {names}")
            if not matches:
                return None
            current = matches[0]
            _assert(not current.is_symlink(), f"symlink in {requested}: {current.relative_to(self.root)}")
            if current.name != component:
                _assert(
                    current.name.isascii() and component.isascii(),
                    f"non-ASCII case alias is not portable: {requested} -> {current.relative_to(self.root)}",
                )
            if index != len(parts) - 1:
                _assert(current.is_dir(), f"non-directory component in {requested}")
        _assert(current.is_file(), f"not a regular file: {requested}")
        return current.relative_to(self.root).as_posix()


def _raw_name(texture):
    # ZzzBMD.cpp::Open2 copies 32, then writes a NUL to FileName[31].
    return texture[:31].split(b"\0", 1)[0]


def _xmassanta_names(texture):
    # OpenNpc (MODEL_LITTLESANTA through +7) shifts bytes 9..12 right
    # and writes the variant digit at byte 9 before passing the slot to OpenTexture.
    for number in range(1, 9):
        buf = bytearray(texture)
        buf[14] = 0
        buf[10:14] = buf[9:13]
        buf[9] = ord(str(number))
        yield f"little-santa-{number}", _raw_name(buf)


def _texture_target(root, tex):
    parts = _parts(tex)
    base = PurePosixPath(parts[-1])
    ext = base.suffix.casefold()
    _assert(ext in SUFFIXES, f"unsupported texture suffix for {tex!r}; the bitmap loader dispatches only JPG/TGA")
    parts[-1] = base.with_suffix(SUFFIXES[ext]).name
    return "/".join([root, *parts])


def _alias_fallback(tex, previously_loaded):
    # FindTextureByName compares the basename of an already cached virtual
    # filename WITH extension to the unmodified texture slot string.
    return previously_loaded if not any(c in tex for c in "/\\") else None


def _model_routes(path):
    rel = PurePosixPath(path)
    group, stem = rel.parts[0].casefold(), rel.stem.casefold()
    if len(rel.parts) > 2:
        subpath = tuple(part.casefold() for part in rel.parts[1:-1])
        exact = NPC_NATIVE_NESTED.get((*subpath, stem)) if group == "npc" else None
        _assert(exact is not None, f"unknown model dispatch for nested path {path}")
        return exact, ("NPC", "npc-common-pass"), None
    if group == "player":
        if stem == "angel":
            return "NPC", None, None
        if stem in {"helper01", "helper02", "helper03"}:
            return "Item", None, None
        if stem == "helper04":
            # MODEL_HORN_OF_DINORANT equals MODEL_HELPER + 3. Skill is
            # opened before the Item bulk attempt in OpenItemTexture.
            return "Skill", ("Item", "item-common-pass"), None
        return "Player", None, None
    if group == "npc":
        if stem == "werequarrel":
            return "Monster", ("NPC", "npc-common-pass"), None
        return "NPC", None, None
    if stem in MULTIMAP:
        root, context = MULTIMAP[stem]
        return root, None, context
    return "Monster", None, None


def _read_slot(resolver, tex_bytes, context, primary, follow, map_context):
    tex = tex_bytes.decode("utf-8", errors="strict")
    if not tex:
        return "empty-bitmap-unknown", [{"context": context, "source": "empty OpenTexture slot; BITMAP_UNKNOWN"}]
    if tex_bytes.startswith(b"hid"):
        return "hidden-bitmap", [{"context": context, "source": "case-sensitive hid prefix; BITMAP_HIDE"}]
    target = _texture_target(primary, tex)
    used = resolver.find(target)
    resolution = "direct"
    if used is None and primary == "Player" and tex.casefold() in PLAYER_PRELOADED:
        preload = _texture_target(PLAYER_PRELOADED[tex.casefold()], tex)
        used = resolver.find(preload)
        if used:
            resolution = "OpenPlayerTextures preload / exact basename cache"
    rows = [{"context": map_context or context, "requested": target, "resolved": used, "source": resolution}]
    if not used:
        rows[-1]["error"] = f"missing required texture {target}"
    if follow is not None:
        subdir, dispatch = follow
        later = _texture_target(subdir, tex)
        next_used = resolver.find(later)
        source = "direct"
        if next_used is None:
            next_used = _alias_fallback(tex, used)
            source = "earlier guaranteed OpenTexture basename cache"
        rows.append({"context": dispatch, "requested": later, "resolved": next_used, "source": source})
        if not next_used:
            rows[-1]["error"] = f"missing texture for {dispatch}: {later}"
    if map_context:
        # The normal C++ branch exists, but known original model call sites
        # instantiate these IDs in their corresponding events, not outside.
        # Still include a present fallback file (for a pack with both roots).
        ordinary = _texture_target("Monster", tex)
        other = resolver.find(ordinary)
        rows.append(
            {
                "context": "outside-source-map",
                "requested": ordinary,
                "resolved": other,
                "source": "conditional default branch; not active at known original call sites",
            }
        )
    return "file", rows


def audit(data: Path, model_paths: list[str]) -> tuple[dict[str, list[dict[str, object]]], list[str]]:
    """Return (per-model slot ledger, sorted out-of-group actual texture paths).

    Raises MaterialError with the completed best-effort ledger and diagnostics
    if a required route is absent or unsupported. Never guesses from filenames
    elsewhere in Data. A missing optional inactive branch is explicitly logged.
    """
    try:
        resolver = _Resolver(data)
    except (OSError, ValueError) as exc:
        raise MaterialError([str(exc)]) from exc
    references, external, errors = {}, set(), []
    seen = set()
    for path in sorted(model_paths):
        try:
            parts = _parts(path)
            _assert(
                "/".join(parts) == path
                and len(parts) >= 2
                and parts[0].casefold() in GROUPS
                and PurePosixPath(path).suffix.casefold() == ".bmd",
                f"invalid model path {path!r}",
            )
            _assert(path.casefold() not in seen, f"duplicate or case-colliding model path {path}")
            seen.add(path.casefold())
            loc = resolver.find(path)
            _assert(loc == path, f"model path missing or its supplied spelling does not match: {path}")
            model = bmd.load(resolver.root / loc)
            routes = _model_routes(path)
        except (OSError, ValueError) as exc:
            errors.append(f"{path}: {exc}")
            continue
        records = references[path] = []
        _audit_model_slots(resolver, model, path, routes, records, errors, external)
    if errors:
        raise MaterialError(errors, references)
    return references, sorted(external, key=lambda value: (value.casefold(), value))


def _audit_model_slots(
    resolver: _Resolver,
    model: bmd.Model,
    path: str,
    routes: tuple[str, tuple[str, str] | None, str | None],
    records: list[dict],
    errors: list[str],
    external: set[str],
) -> None:
    primary, follow, map_context = routes
    for index, slot in enumerate(model.meshes):
        raw = _raw_name(slot.texture_name)
        record = {
            "slot": index,
            "name": raw.decode("utf-8", errors="replace"),
            "used_by_meshes": [i for i, m in enumerate(model.meshes) if m.texture == index],
            "kind": "unresolved",
            "routes": [],
        }
        records.append(record)
        santa = path.casefold() == "npc/xmassanta.bmd" and index == 0
        variants = _xmassanta_names(slot.texture_name) if santa else (("initial", raw),)
        for context, name in variants:
            try:
                kind, rows = _read_slot(resolver, name, context, primary, follow, map_context)
                if record["kind"] in ("unresolved", kind):
                    record["kind"] = kind
                else:
                    record["kind"] = "variant-mixed"
                record["routes"].extend(rows)
                _add_route_diagnostics(path, index, context, rows, errors, external)
            except (OSError, ValueError) as exc:
                message = f"{path} slot {index} ({context}): {exc}"
                errors.append(message)
                record["routes"].append({"context": context, "error": str(exc)})


def _add_route_diagnostics(
    path: str,
    index: int,
    context: str,
    rows: list[dict],
    errors: list[str],
    external: set[str],
) -> None:
    for row in rows:
        if "error" in row:
            errors.append(f"{path} slot {index} ({context}): {row['error']}")
        target = row.get("resolved")
        if target and target.split("/", 1)[0].casefold() not in GROUPS:
            external.add(target)
