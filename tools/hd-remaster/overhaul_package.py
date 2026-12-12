"""Write and verify deterministic, private OPEN-MU Rebuilt-v2 package volumes.

Build requires the original Data directory locally. Verify/install require only
Python 3.11+; installation also checks the local original files before publishing
a new overlay. No command modifies an original or an existing installed overlay.
"""

from __future__ import annotations

from collections.abc import Iterable

import argparse
from contextlib import ExitStack
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import struct
import tempfile
import unicodedata
import zipfile
import zlib

MAGIC = b"MURMD002"
HEADER = struct.Struct("<8s9I")
KINDS = {".bmd": 0, ".ozj": 1, ".ozt": 2}
LIMITS = (128 << 20, (4096**2 * 4) + (1 << 20), (4096**2 * 4) + (1 << 20))
MAX_VOLUME = 140_000_000  # exclusive, decimal MB
MAX_MANIFEST = 32 << 20
MAX_AUXILIARY = 64 << 20
MAX_RECORDS = 55_000
INSTALL_PREFIX = "Data/HDCache/Rebuilt-v2/"
DOMAINS = {"player", "npc", "item", "monster", "interface", "logo", "skill", "effect"}
ATLAS_EVIDENCE = "imagegen-atlases.json"
EVIDENCE_NAMES = {
    ATLAS_EVIDENCE,
    "art-references.csv",
    "textures.csv",
    "models.csv",
    "summary.json",
    "bake-summary.json",
    "texture-summary.json",
    "model-summary.json",
    "coverage.json",
    "uv-coverage.json",
    "blender-uv-bake.json",
    "art-plan.json",
    "imagegen-prompts.json",
    "seven-base-professions.json",
    "named-npc-routes.json",
    "stage-b-provenance.json",
    "source-match.json",
}
TABLE = str.maketrans("ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz")


def ascii_lower(s: str) -> str:
    return s.translate(TABLE)


def crc(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def is_domain(name: str) -> bool:
    return name in DOMAINS or bool(re.fullmatch(r"(?:world|object)[1-9][0-9]?", name))


def route(rel: str) -> str:
    return ascii_lower("/".join(path_parts(rel)))


def path_parts(name: str) -> list[str]:
    if not name or len(name.encode("utf-8")) > 1024:
        raise ValueError("empty or overlong relative path")
    parts = name.split("/")
    for p in parts:
        if (
            not p
            or p in (".", "..")
            or p.endswith((".", " "))
            or any(ord(c) < 32 or c in '<>:"\\|?*' for c in p)
            or len(p.encode("utf-8")) > 240
            or p != unicodedata.normalize("NFC", p)
        ):
            raise ValueError(f"unsafe portable path: {name!r}")
        if re.fullmatch(
            r"(?i)(?:con|prn|aux|nul|com[0-9¹²³]|lpt[0-9¹²³]|conin\$|conout\$)", p.split(".")[0].rstrip()
        ):
            raise ValueError(f"reserved portable path: {name!r}")
    return parts


def portable_key(name: str) -> str:
    path_parts(name)
    return name.casefold()


def file_status(p: Path, *, missing: bool = False) -> os.stat_result | None:
    try:
        s = p.lstat()
    except FileNotFoundError:
        if missing:
            return None
        raise
    if stat.S_ISLNK(s.st_mode) or getattr(s, "st_file_attributes", 0) & 0x400:
        raise ValueError(f"symbolic link or reparse point refused: {p}")
    return s


def checked_path(p: Path, *, directory: bool = False, missing: bool = False) -> Path:
    p = p.absolute()
    if ".." in p.parts:
        raise ValueError(f"non-canonical local path: {p}")
    for parent in reversed(p.parents):
        if not stat.S_ISDIR(file_status(parent).st_mode):
            raise ValueError(f"not a directory: {parent}")
    s = file_status(p, missing=missing)
    if s and not (stat.S_ISDIR if directory else stat.S_ISREG)(s.st_mode):
        raise ValueError(f"unexpected filesystem object: {p}")
    return p


def fresh_directory(p: Path) -> Path:
    p = checked_path(p, directory=True, missing=True)
    if file_status(p, missing=True):
        raise FileExistsError(f"refusing to replace existing directory: {p}")
    return p


def independent(output: Path, *inputs: Path) -> None:
    if any(output == p or output.is_relative_to(p) or p.is_relative_to(output) for p in inputs):
        raise ValueError("input and output trees must be separate and non-nested")


def _walk(root: Path, *, assets: bool):
    def walk(p: Path):
        seen = set()
        for entry in sorted(p.iterdir()):
            name = entry.relative_to(root).as_posix()
            key = portable_key(entry.name)
            if key in seen:
                raise ValueError(f"case-insensitive path collision: {entry}")
            seen.add(key)
            if assets and p == root and not is_domain(ascii_lower(entry.name)):
                continue
            mode = file_status(entry).st_mode
            if stat.S_ISDIR(mode):
                yield from walk(entry)
            elif stat.S_ISREG(mode):
                if not assets or ascii_lower(entry.suffix) in KINDS:
                    yield name, entry
            else:
                raise ValueError(f"non-regular filesystem object: {entry}")

    yield from walk(root)


def asset_index(root: Path) -> dict[str, Path]:
    return {route(rel): p for rel, p in _walk(root, assets=True)}


def bounded_bytes(p: Path, limit: int) -> bytes:
    if not 0 < file_status(p).st_size <= limit:
        raise ValueError(f"invalid input size: {p}")
    with p.open("rb") as stream:
        data = stream.read(limit + 1)
    if not 0 < len(data) <= limit:
        raise ValueError(f"invalid input size: {p}")
    return data


# Header inspection suffices for install validation; full image decode/render is
# independently checked at bake time and by the native client.
def texture_dimensions(kind: int, raw: bytes) -> tuple[int, int]:
    if kind == 2:
        if len(raw) < 22 or raw[20] != 32:
            raise ValueError("invalid 32-bit OZT")
        w, h = struct.unpack_from("<HH", raw, 16)
        if 22 + w * h * 4 != len(raw):
            raise ValueError("invalid OZT payload length")
    elif kind == 1:
        w, h = _jpeg_dimensions(raw)
    else:
        raise ValueError("not a texture kind")
    if not (0 < w <= 4096 and 0 < h <= 4096):
        raise ValueError("image exceeds 4096-pixel dimension")
    return w, h


def _jpeg_dimensions(raw: bytes) -> tuple[int, int]:
    if len(raw) < 27 or raw[24:26] != b"\xff\xd8":
        raise ValueError("missing OZJ JPEG stream")
    off = 26
    w = h = 0
    while off < min(len(raw), 1 << 20):
        if raw[off] != 0xFF:
            raise ValueError("invalid OZJ JPEG marker")
        while off < len(raw) and raw[off] == 0xFF:
            off += 1
        if off + 2 >= len(raw):
            break
        marker = raw[off]
        off += 1
        span = struct.unpack_from(">H", raw, off)[0]
        if span < 2 or off + span > len(raw):
            break
        if marker in (0xC0, 0xC1, 0xC2):
            if span < 8 or raw[off + 2] != 8:
                break
            h, w = struct.unpack_from(">HH", raw, off + 3)
            break
        if marker in (0xDA, 0xD9):
            break
        off += span
    else:
        raise ValueError("missing OZJ JPEG frame marker")
    if w == h == 0:
        raise ValueError("invalid OZJ JPEG frame")
    return w, h


def source_dimensions(kind: int, source: bytes) -> tuple[int, int]:
    if kind == 2 and len(source) >= 22:
        # Legacy originals can have a TGA v2 footer; preserve header dimensions.
        w, h = struct.unpack_from("<HH", source, 16)
        if source[20] == 32 and 0 < w <= 4096 and 0 < h <= 4096 and 22 + w * h * 4 <= len(source):
            return w, h
    return texture_dimensions(kind, source)


def check_asset_key(key: str) -> int:
    if route(key) != key or "/" not in key or not is_domain(key.split("/")[0]):
        raise ValueError(f"invalid overlay route: {key}")
    try:
        return KINDS[Path(key).suffix]
    except KeyError:
        raise ValueError(f"unsupported art extension: {key}") from None


def uses_shared_rig(key: str, kind: int) -> bool:
    return kind == 0 and key.startswith("player/") and key != "player/player.bmd"


def check_scaling(kind: int, key: str, original: bytes, payload: bytes) -> int:
    sw, sh = source_dimensions(kind, original)
    w, h = texture_dimensions(kind, payload)
    if w % sw or h % sh or w // sw != h // sh:
        raise ValueError(f"texture scaling must uniformly preserve logical aspect: {key}")
    scale = w // sw
    if scale < 2 or scale & (scale - 1):
        raise ValueError(f"texture scale must be a power of two and at least 2x: {key}")
    return max(w, h)


def make_record(key: str, original: bytes, payload: bytes, rig: bytes = b"") -> bytes:
    kind = check_asset_key(key)
    if not (0 < len(original) <= LIMITS[kind] and 0 < len(payload) <= LIMITS[kind]):
        raise ValueError(f"oversized asset: {key}")
    dimension = 0
    if kind:
        dimension = check_scaling(kind, key, original, payload)
    elif not payload.startswith((b"BMD\x0a", b"BMD\x0c")):
        raise ValueError(f"invalid BMD result: {key}")
    if uses_shared_rig(key, kind) != bool(rig):
        raise ValueError(f"missing or unexpected renderer rig: {key}")
    return (
        HEADER.pack(
            MAGIC,
            kind,
            len(original),
            crc(original),
            len(rig),
            crc(rig),
            len(payload),
            crc(payload),
            dimension,
            crc(key.encode("utf-8")),
        )
        + payload
    )


def validate_record(
    key: str,
    raw: bytes,
    originals: dict[str, Path] | None = None,
    fingerprints: dict[str, tuple[int, int]] | None = None,
) -> None:
    kind = check_asset_key(key)
    if len(raw) <= HEADER.size:
        raise ValueError(f"truncated record: {key}")
    magic, ck, olen, ocrc, rlen, rcrc, plen, pcrc, dim, kcrc = HEADER.unpack_from(raw)
    payload = memoryview(raw)[HEADER.size :]
    if (
        magic != MAGIC
        or ck != kind
        or plen != len(payload)
        or not 0 < plen <= LIMITS[kind]
        or not 0 < olen <= LIMITS[kind]
        or pcrc != crc(payload)
        or kcrc != crc(key.encode("utf-8"))
    ):
        raise ValueError(f"overlay payload or original identity invalid: {key}")
    if kind:
        if dim != max(texture_dimensions(kind, payload)):
            raise ValueError(f"invalid overlay dimension: {key}")
    elif dim or bytes(payload[:4]) not in (b"BMD\x0a", b"BMD\x0c"):
        raise ValueError(f"invalid overlay model: {key}")
    if uses_shared_rig(key, kind):
        if not 0 < rlen <= LIMITS[0]:
            raise ValueError(f"invalid shared rig identity: {key}")
    elif rlen or rcrc:
        raise ValueError(f"unexpected shared rig identity: {key}")
    if originals is not None:

        def compare(rel: str, size: int, checksum: int) -> bytes | None:
            if rel not in originals:
                raise ValueError(f"installed original missing: {rel}")
            fpath = originals[rel]
            source = None
            if fingerprints is None or rel not in fingerprints:
                source = bounded_bytes(fpath, LIMITS[KINDS[fpath.suffix.lower()]])
                result = len(source), crc(source)
                if fingerprints is not None and rel == "player/player.bmd":
                    fingerprints[rel] = result  # Only shared rig repeats.
            else:
                result = fingerprints[rel]
            if result != (size, checksum):
                raise ValueError(f"installed original size/CRC mismatch: {rel}")
            return source

        source = compare(key, olen, ocrc)
        if kind:
            check_scaling(kind, key, source, payload)
        if rlen:
            compare("player/player.bmd", rlen, rcrc)


def descriptor(raw: bytes, name: str) -> dict:
    return {"path": name, "bytes": len(raw), "sha256": hashlib.sha256(raw).hexdigest()}


def digest_file(p: Path) -> str:
    with p.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


class Volumes:
    # Stored ZIP entries permit an exact upper bound before writing; there are
    # no timestamps, ACLs, comments, ZIP64, or extra fields in generated volumes.
    def __init__(self, output: Path, cap: int) -> None:
        self.output, self.cap = output, cap
        self.archives = []
        self.archive = None
        self.kind = ""
        self.size = 22
        self.rows = []
        self.path = None

    def close(self) -> None:
        if self.archive:
            self.archive.close()
            self.archive = None
            actual = self.path.stat().st_size
            if actual != self.size or actual >= self.cap:
                raise ValueError(f"archive is not below its declared cap: {self.path.name}")
            self.archives.append(
                {
                    "file": self.path.name,
                    "kind": self.kind,
                    "bytes": actual,
                    "sha256": digest_file(self.path),
                    "entries": self.rows,
                }
            )

    def append(self, kind: str, name: str, raw: bytes) -> None:
        path_parts(name)
        cost = len(raw) + 76 + len(name.encode("utf-8")) * 2
        if cost + 22 >= self.cap:
            raise ValueError(f"one member cannot fit in a single volume: {name}")
        if self.archive and (kind != self.kind or cost + self.size >= self.cap or len(self.rows) >= 65_534):
            self.close()
        if self.archive is None:
            seq = 1 + sum(row["kind"] == kind for row in self.archives)
            self.path = self.output / f"MU-HD-v2-{kind}-{seq:03d}.zip"
            self.archive = zipfile.ZipFile(self.path, "x", compression=zipfile.ZIP_STORED, allowZip64=False)
            self.kind, self.size, self.rows = kind, 22, []
        info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
        info.create_system = 3
        info.external_attr = (stat.S_IFREG | 0o644) << 16
        self.archive.writestr(info, raw)
        self.size += cost
        self.rows.append(descriptor(raw, name))

    def __enter__(self):
        return self

    def __exit__(self, exc_type, *_):
        if exc_type is None:
            self.close()
        elif self.archive:
            self.archive.close()


INSTALL_TEXT = """# OPEN-MU 高清资源 v2 安装
下载 packages.json、overhaul_package.py 和文件名含 `-install-` 的所有 ZIP，放在同一文件夹。
`-references-` 含生成候选原图和可复现清单，不是安装件。可不下载。
此批次需要支持 Rebuilt-v2 的客户端，必须已有对应版本的原版 Data。
关闭游戏后，推荐先运行校验安装器。不使用校验安装器时，把每个安装 ZIP 内的 Data 解压到客户端根目录，保留目录结构。
硬盘上的新文件只应位于 Data/HDCache/Rebuilt-v2，不要覆盖任何原素材。
推荐使用 Python 3.11+ 的校验安装器，避免覆盖旧包：
`python overhaul_package.py install packages.json "客户端根目录"`
这会验证所有安装分卷的 SHA-256、逐资源 SHA-256 与原版大小/CRC，失败不发布目录。
如需要安装新版，先备份/移走已有 Data/HDCache/Rebuilt-v2（请勿删除 Rebuilt-v1）。
检查完整下载（包含可选参考分卷和本说明文件）：`python overhaul_package.py verify packages.json`
仅安装分卷校验：`python overhaul_package.py verify packages.json --install-only`
卸载：关闭游戏后，仅移走 Data/HDCache/Rebuilt-v2。
"""


def collect_evidence(paths: Path | Iterable[Path] | None) -> dict[str, Path]:
    if paths is None:
        return {}
    if isinstance(paths, Path):
        paths = (paths,)
    result = {}
    for root in paths:
        for name in sorted(EVIDENCE_NAMES):
            p = root / name
            if not file_status(p, missing=True):
                continue
            if name in result:
                raise ValueError(f"duplicate evidence file across inputs: {name}")
            result[name] = checked_path(p)
    return result


def atlas_reference_inputs(files: dict[str, Path], images: dict[str, Path]) -> tuple[set, dict]:
    """Allow extra reference files only when raw atlases and crops are sealed together."""
    raw_names = {name for name in images if name.startswith("atlases/")}
    source = files.get(ATLAS_EVIDENCE)
    if not source:
        if raw_names:
            raise ValueError("raw atlas exists without its reference evidence")
        return set(), {}
    data = json.loads(bounded_bytes(source, 4 << 20))
    entries = data["atlases"]
    if data["format"] != "openmu-coverage-atlas-set-v1" or not isinstance(entries, list) or not entries:
        raise ValueError("invalid atlas archive evidence")
    expected, crops = set(), {}
    for item in entries:
        raw_hash = item["raw_sha256"]
        name = f"atlases/{raw_hash}.png"
        if (not _sha_shape(raw_hash) or name in expected or name not in raw_names
                or images[name].stat().st_size != item["raw_bytes"] or digest_file(images[name]) != raw_hash):
            raise ValueError("raw atlas missing, duplicated, or different from its exact SHA-256")
        expected.add(name)
        for crop in item["cells"]:
            key = crop["id"]
            if not _sha_shape(key) or key in crops or not _sha_shape(crop["crop_sha256"]):
                raise ValueError("duplicate or invalid atlas crop identity")
            crops[key] = crop
    if raw_names != expected:
        raise ValueError("unexpected raw atlas reference")
    return expected, crops


class EvidenceGate:
    def __init__(self, files: dict[str, Path], images: dict[str, Path]):
        self.rows = {}
        self.refs = {}
        self.accepted = {}
        self.included = set()
        self.stats = {"registered_candidates": 0, "accepted_references": 0, "imagegen_baked": 0}
        atlas_files, atlas_crops = atlas_reference_inputs(files, images)
        seen_atlas_crops = set()
        if atlas_files:
            self.stats.update(imagegen_atlas_outputs=len(atlas_files), imagegen_atlas_crops=len(atlas_crops))

        def items(name):
            p = files.get(name)
            if p:
                if not 0 < p.stat().st_size <= MAX_AUXILIARY:
                    raise ValueError(f"invalid evidence table length: {name}")
                with p.open("r", newline="", encoding="utf-8") as stream:
                    yield from csv.DictReader(stream)

        for name, status in (("textures.csv", "baked"), ("models.csv", "refined")):
            for row in items(name):
                if row["status"] != status:
                    continue
                key = route(row["path"])
                kind = check_asset_key(key)
                if (
                    key in self.rows
                    or (kind == 0) != (status == "refined")
                    or not _sha_shape(row["source_sha256"])
                    or not _sha_shape(row["output_sha256"])
                ):
                    raise ValueError(f"duplicate/invalid successful evidence row: {key}")
                self.rows[key] = row
        for ref in items("art-references.csv"):
            name = ref["file_name"]
            path_parts(name)
            if name in self.refs or "/" in name:
                raise ValueError(f"duplicate/invalid art reference filename: {name}")
            self.refs[name] = ref
            crop = atlas_crops.get(ref.get("key", ""))
            if ref.get("reference_origin") == "atlas-crop-v1":
                if (not crop or crop["path"] != ref["path"] or crop["crop_sha256"] != ref["sha256"]
                        or ref["key"] in seen_atlas_crops):
                    raise ValueError("atlas crop is missing or differs from its source binding")
                seen_atlas_crops.add(ref["key"])
            elif crop:
                raise ValueError("an atlas crop cannot masquerade as a direct tool PNG")
            key = route(ref["path"])
            if check_asset_key(key) == 0 or ref["status"] not in ("missing", "accepted", "rejected"):
                raise ValueError(f"unexpected art reference status or route: {name}")
            if ref["status"] == "missing":
                if name in images:
                    raise ValueError(f"candidate present but not registered: {name}")
                continue
            if name not in images or not _sha_shape(ref["sha256"]) or digest_file(images[name]) != ref["sha256"]:
                raise ValueError(f"art reference file is missing, invalid or differs from evidence: {name}")
            self.stats["registered_candidates"] += 1
            if ref["status"] == "accepted":
                if key in self.accepted or key not in self.rows:
                    raise ValueError(f"no unique baked result for accepted art reference: {key}")
                row = self.rows[key]
                if (
                    row.get("reference_sha256") != ref["sha256"]
                    or row["output_sha256"] != ref["baked_output_sha256"]
                ):
                    raise ValueError(f"baked/reference SHA-256 link changed: {key}")
                self.accepted[key] = ref
        if seen_atlas_crops != atlas_crops.keys():
            raise ValueError("an atlas crop has no individual art-references.csv row")
        if images.keys() - self.refs.keys() - atlas_files:
            raise ValueError("an input image has no art-references.csv row")

    def asset(self, key: str, source: bytes, payload: bytes) -> None:
        if key not in self.rows:
            raise ValueError(f"asset does not have a successful evidence row: {key}")
        row = self.rows[key]
        if (
            hashlib.sha256(source).hexdigest() != row["source_sha256"]
            or hashlib.sha256(payload).hexdigest() != row["output_sha256"]
        ):
            raise ValueError(f"original/baked SHA-256 differs from evidence: {key}")
        self.included.add(key)
        if key in self.accepted:
            self.stats["accepted_references"] += 1
        if row.get("method") == "imagegen-registered":
            if self.accepted.get(key, {}).get("tool_provenance") != "OpenAI built-in ImageGen":
                raise ValueError(f"asset claims ImageGen without accepted tool provenance: {key}")
            self.stats["imagegen_baked"] += 1

    def finish(self) -> dict:
        missing = self.rows.keys() - self.included
        if missing:
            raise ValueError(f"successful evidence row missing from transformed payload: {min(missing)}")
        return self.stats


def build(
    data: Path,
    baked: Path,
    out: Path,
    *,
    references: Path | None = None,
    evidence: Path | Iterable[Path] | None = None,
    models: Path | None = None,
    cap: int = MAX_VOLUME,
    require_evidence: bool = False,
) -> dict:
    if not 128 < cap <= MAX_VOLUME:
        raise ValueError(f"per-ZIP exclusive cap must be at most {MAX_VOLUME} bytes")
    data = checked_path(data, directory=True)
    baked = checked_path(baked, directory=True)
    out = fresh_directory(out)
    references = checked_path(references, directory=True) if references else None
    evidence_dirs = tuple(
        checked_path(p, directory=True) for p in ((evidence,) if isinstance(evidence, Path) else (evidence or ()))
    )
    models = checked_path(models, directory=True) if models else None
    independent(out, data, baked, *evidence_dirs, *(p for p in (references, models) if p))
    evidence_files = collect_evidence(evidence_dirs)
    images = (
        {
            rel: p
            for rel, p in _walk(references, assets=False)
            if p.suffix.lower() in (".png", ".webp", ".jpg", ".jpeg")
        }
        if references
        else {}
    )
    gate = EvidenceGate(evidence_files, images) if require_evidence else None
    original = asset_index(data)
    overlay = asset_index(baked)
    if models:
        additions = asset_index(models)
        if overlay.keys() & additions.keys() or any(not k.endswith(".bmd") for k in additions):
            raise ValueError("model input must contain only unique BMD routes")
        overlay.update(additions)
    if not overlay or len(overlay) > MAX_RECORDS:
        raise ValueError("missing or oversized set of baked assets")
    with tempfile.TemporaryDirectory(prefix=".v2-pack-", dir=out.parent) as staging:
        root = Path(staging) / "publish"
        root.mkdir(mode=0o700)
        with Volumes(root, cap) as volumes:
            valid_count = _write_overlay_records(volumes, original, overlay, gate)
            for name, p in sorted(images.items()):
                volumes.append("references", "references/" + name, bounded_bytes(p, MAX_AUXILIARY))
            for name, p in sorted(evidence_files.items()):
                volumes.append("references", f"evidence/{name}", bounded_bytes(p, MAX_AUXILIARY))
        (root / "安装说明.md").write_text(INSTALL_TEXT, encoding="utf-8")
        # Include a standalone checksum+install script alongside the archives;
        # build-only deps are intentionally not required by this file.
        shutil.copyfile(Path(__file__), root / "overhaul_package.py")
        files = [
            {"file": n, "bytes": (root / n).stat().st_size, "sha256": digest_file(root / n)}
            for n in ("安装说明.md", "overhaul_package.py")
        ]
        manifest = {
            "format": "openmu-rebuilt-v2-packages",
            "max_volume_bytes_exclusive": cap,
            "assets": valid_count,
            "packages": volumes.archives,
            "files": files,
        }
        if gate:
            manifest["verified_evidence"] = gate.finish()
        mp = root / "packages.json"
        mp.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        verify(mp)
        if file_status(out, missing=True):
            raise FileExistsError(f"output appeared during build: {out}")
        root.rename(out)
    return manifest


def _write_overlay_records(
    volumes: Volumes,
    original: dict[str, Path],
    overlay: dict[str, Path],
    gate: EvidenceGate | None,
) -> int:
    valid_count = 0
    rig = None
    for key, file in sorted(overlay.items()):
        kind = check_asset_key(key)
        if key not in original:
            raise ValueError(f"baked asset absent in original Data: {key}")
        source = bounded_bytes(original[key], LIMITS[kind])
        payload = bounded_bytes(file, LIMITS[kind])
        if source == payload:
            continue  # no stock bytes appear inside an otherwise installable package
        ext = b""
        if uses_shared_rig(key, kind):
            if rig is None:
                rig = _read_shared_rig(original)
            ext = rig
        if gate:
            gate.asset(key, source, payload)
        record = make_record(key, source, payload, ext)
        volumes.append("install", INSTALL_PREFIX + key + ".mhd", record)
        valid_count += 1
    if not valid_count:
        raise ValueError("there are no transformed assets to package")
    return valid_count


def _read_shared_rig(original: dict[str, Path]) -> bytes:
    rig_path = original.get("player/player.bmd")
    if rig_path is None:
        raise ValueError("missing shared original Player/Player.bmd")
    return bounded_bytes(rig_path, LIMITS[0])


def _sha_shape(value) -> bool:
    return isinstance(value, str) and bool(re.fullmatch(r"[a-f0-9]{64}", value))


def _is_size(size, limit: int) -> bool:
    return type(size) is int and 0 < size < limit


def _unique_json(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate manifest key: {key}")
        result[key] = value
    return result


def _read_manifest(manifest: Path):
    manifest = checked_path(manifest)
    obj = json.loads(bounded_bytes(manifest, MAX_MANIFEST), object_pairs_hook=_unique_json)
    if not isinstance(obj, dict) or obj.get("format") != "openmu-rebuilt-v2-packages":
        raise ValueError("unsupported package manifest format")
    cap, packs = obj.get("max_volume_bytes_exclusive"), obj.get("packages")
    if type(cap) is not int or not 128 < cap <= MAX_VOLUME or not isinstance(packs, list) or not packs:
        raise ValueError("invalid package count or volume cap")
    if not _is_size(obj.get("assets"), MAX_RECORDS + 1):
        raise ValueError("invalid manifest record count")
    records, total = 0, 0
    member_names, zip_names = set(), set()
    for pack in packs:
        kind, filename = pack["kind"], pack["file"]
        if kind not in ("install", "references") or not re.fullmatch(
            fr"MU-HD-v2-{kind}-[0-9]{{3,6}}\.zip", filename
        ):
            raise ValueError("invalid or unexpected package filename")
        if filename in zip_names or not _is_size(pack["bytes"], cap) or not _sha_shape(pack["sha256"]):
            raise ValueError(f"duplicate volume or invalid hash/size: {filename}")
        zip_names.add(filename)
        if not pack["entries"] or not isinstance(pack["entries"], list):
            raise ValueError(f"invalid archive entries: {filename}")
        for member in pack["entries"]:
            name = member["path"]
            key = portable_key(name)
            total += 1
            if total > MAX_RECORDS or key in member_names or not _sha_shape(member["sha256"]):
                raise ValueError(f"duplicate or invalid member: {name}")
            member_names.add(key)
            lim = _member_payload_limit(name, kind)
            records += kind == "install"
            if not _is_size(member["bytes"], lim + 1):
                raise ValueError(f"invalid member length: {name}")
    if records != obj["assets"]:
        raise ValueError("manifest record count does not match entries")
    extra = obj.get("files")
    if not isinstance(extra, list) or sorted(f["file"] for f in extra) != sorted(
        ("安装说明.md", "overhaul_package.py")
    ):
        raise ValueError("unexpected auxiliary files")
    if any(not _is_size(f.get("bytes"), MAX_AUXILIARY + 1) or not _sha_shape(f.get("sha256")) for f in extra):
        raise ValueError("invalid auxiliary hash or length")
    return manifest, obj


def _member_payload_limit(name: str, kind: str) -> int:
    if kind == "install":
        if not name.startswith(INSTALL_PREFIX) or not name.endswith(".mhd"):
            raise ValueError(f"invalid overlay archive path: {name}")
        fmt = check_asset_key(name[len(INSTALL_PREFIX) : -4])
        lim = LIMITS[fmt] + HEADER.size
    else:
        if name.startswith("evidence/"):
            if name[len("evidence/") :] not in EVIDENCE_NAMES:
                raise ValueError(f"unexpected evidence file: {name}")
        elif not name.startswith("references/") or Path(name).suffix.lower() not in (
            ".png",
            ".webp",
            ".jpg",
            ".jpeg",
        ):
            raise ValueError(f"unexpected reference file: {name}")
        lim = MAX_AUXILIARY
    return lim


def _visit(manifest: Path, *, install_only: bool, writer=None, original=None) -> dict:
    mp, obj = _read_manifest(manifest)
    shared = {}
    for p in obj["packages"]:
        kind = p["kind"]
        if install_only and kind != "install":
            continue
        filename = checked_path(mp.parent / p["file"])
        if filename.stat().st_size != p["bytes"]:
            raise ValueError(f"incorrect ZIP length: {filename.name}")
        with filename.open("rb") as fh:
            if hashlib.file_digest(fh, "sha256").hexdigest() != p["sha256"]:
                raise ValueError(f"incorrect ZIP SHA-256: {filename.name}")
            fh.seek(0)
            with zipfile.ZipFile(fh) as zip:
                info = zip.infolist()
                if len(info) != len(p["entries"]) or zip.comment:
                    raise ValueError(f"unexpected ZIP contents: {filename.name}")
                _verify_zip_members(zip, info, p["entries"], kind, writer, original, shared)
    if not install_only:
        for f in obj["files"]:
            path = checked_path(mp.parent / f["file"])
            if path.stat().st_size != f["bytes"] or digest_file(path) != f["sha256"]:
                raise ValueError(f"auxiliary file SHA-256/size mismatch: {path.name}")
    return obj


def _verify_zip_members(
    zip: zipfile.ZipFile,
    info: list[zipfile.ZipInfo],
    entries: list[dict],
    kind: str,
    writer,
    original,
    shared: dict,
) -> None:
    for i, member in enumerate(entries):
        item = info[i]
        name = member["path"]
        if (
            item.filename != name
            or item.orig_filename != name
            or item.is_dir()
            or item.file_size != member["bytes"]
            or item.compress_size != item.file_size
            or item.compress_type != zipfile.ZIP_STORED
            or item.flag_bits & 1
            or (item.external_attr >> 16) & 0o170000 != stat.S_IFREG
        ):
            raise ValueError(f"unexpected ZIP member: {name}")
        with zip.open(item) as inp:
            raw = inp.read(item.file_size + 1)
        if descriptor(raw, name) != member:
            raise ValueError(f"member SHA-256 mismatch: {name}")
        if kind == "install":
            key = name[len(INSTALL_PREFIX) : -4]
            validate_record(key, raw, original, shared)
            if writer:
                writer(key, raw)


def verify(manifest: Path, *, install_only: bool = False) -> dict:
    return _visit(manifest, install_only=install_only)


def install(manifest: Path, client: Path) -> dict:
    client = checked_path(client, directory=True)
    data = checked_path(client / "Data", directory=True)
    # Existing v1/cache state is preserved. Reject any case-alias at the
    # publication destination, even on case-sensitive filesystems.
    caches = [p for p in data.iterdir() if ascii_lower(p.name) == "hdcache"]
    if caches and (len(caches) != 1 or caches[0].name != "HDCache"):
        raise ValueError("ambiguous HDCache name; use exactly Data/HDCache")
    cache = checked_path(data / "HDCache", directory=True, missing=True)
    cache.mkdir(mode=0o700, exist_ok=True)
    target = cache / "Rebuilt-v2"
    lock = cache / ".rebuilt-v2-install.lock"
    with ExitStack() as stack:
        file = lock.open("xb")
        stack.callback(lock.unlink)
        stack.callback(file.close)

        def reject_existing():
            if any(ascii_lower(p.name) == ascii_lower(target.name) for p in cache.iterdir()):
                raise FileExistsError(f"existing overlay will not be overwritten: {target}")

        reject_existing()
        staging = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix=".v2-stage-", dir=cache)))

        def writer(key, raw):
            p = staging / (key + ".mhd")
            p.parent.mkdir(parents=True, exist_ok=True)
            with p.open("xb") as out:
                out.write(raw)

        result = _visit(manifest, install_only=True, writer=writer, original=asset_index(data))
        reject_existing()
        staging.rename(target)
        return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(required=True, dest="command")
    q = sub.add_parser("build")
    for name in ("data", "baked", "out"):
        q.add_argument(f"--{name}", type=Path, required=True)
    for name in ("references", "models"):
        q.add_argument(f"--{name}", type=Path)
    q.add_argument("--evidence", type=Path, action="append")
    q.add_argument("--require-evidence", action="store_true")
    q.add_argument("--max-volume-bytes", type=int, default=MAX_VOLUME)
    q = sub.add_parser("verify")
    q.add_argument("manifest", type=Path)
    q.add_argument("--install-only", action="store_true")
    q = sub.add_parser("install")
    q.add_argument("manifest", type=Path)
    q.add_argument("client", type=Path)
    try:
        a = parser.parse_args()
        if a.command == "build":
            obj = build(
                a.data,
                a.baked,
                a.out,
                references=a.references,
                evidence=a.evidence,
                models=a.models,
                cap=a.max_volume_bytes,
                require_evidence=a.require_evidence,
            )
        elif a.command == "verify":
            obj = verify(a.manifest, install_only=a.install_only)
        else:
            obj = install(a.manifest, a.client)
    except (OSError, ValueError, KeyError, AttributeError, TypeError, RuntimeError, zipfile.BadZipFile) as exc:
        parser.exit(2, f"Rebuilt-v2: {exc}\n")
    print(
        f"{a.command}: {obj['assets']} overlay assets, "
        f"{sum(x['kind'] == 'install' for x in obj['packages'])} install volumes"
    )


if __name__ == "__main__":
    main()
