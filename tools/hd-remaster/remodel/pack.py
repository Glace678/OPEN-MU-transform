"""Package rebuilt assets without bundling their original BMD or texture files.
Entry: package reads verified build journals and writes independent ZIP volumes.
record binds each payload to the source and optional rig bytes.
The fixed little-endian header must stay compatible with the Rebuilt-v1 C++ reader.
CRC uses unsigned 32 bits; the relative path hash folds ASCII uppercase only.
"""

import argparse
import binascii
import hashlib
import json
from pathlib import Path
import struct
import sys
import zipfile

KINDS = {".bmd": 0, ".ozj": 1, ".ozt": 2}
HEADER = struct.Struct("<8s9I")
RECORD_MAGIC = b"MURMD001"
CRC32_MASK = 0xFFFFFFFF
ASCII_LOWERCASE = str.maketrans("ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz")


def key(relative_path: str) -> str:
    return relative_path.translate(ASCII_LOWERCASE)


def crc(raw: bytes) -> int:
    return binascii.crc32(raw) & CRC32_MASK


def record(rel: str, source: bytes, result: bytes, rig: bytes = b"", dimension: int = 0) -> bytes:
    kind = KINDS[Path(rel).suffix.lower()]
    path_checksum = crc(key(rel).encode())
    header = HEADER.pack(
        RECORD_MAGIC,
        kind,
        len(source),
        crc(source),
        len(rig),
        crc(rig),
        len(result),
        crc(result),
        dimension,
        path_checksum,
    )
    return header + result


def package(src: Path, run: Path, out: Path, part_mib: int = 160) -> None:
    src = src.resolve()
    run = run.resolve()
    out = out.resolve()
    if not (run / "complete.json").is_file():
        raise ValueError("build is incomplete")
    if out.exists() or out == src or src in out.parents or out in src.parents or run in out.parents:
        raise ValueError("new separate package directory required")
    out.mkdir(parents=True, mode=0o700)
    cat = json.loads((run / "source.json").read_text())
    rows = []
    for p in sorted(run.glob("mesh-*.jsonl")):
        rows.extend((r["path"], r["output_sha256"], 0) for r in map(json.loads, p.read_text().splitlines()))
    rows.extend(
        (r["path"], r["sha256"], max(1 << (n - 1).bit_length() for n in r["result_size"]))
        for r in map(json.loads, (run / "textures.jsonl").read_text().splitlines())
    )
    rigrel = next(k for k in cat if k.lower() == "player/player.bmd")
    rig = (src / rigrel).read_bytes()
    if hashlib.sha256(rig).hexdigest() != cat[rigrel]["sha256"]:
        raise ValueError("changed Player rig")
    archives = []
    z = None
    group = ""
    num = 0
    last = 0
    try:
        for rel, expected, dim in sorted(rows, key=lambda a: key(a[0])):
            a = (src / rel).read_bytes()
            b = (run / "Data" / rel).read_bytes()
            if hashlib.sha256(b).hexdigest() != expected or hashlib.sha256(a).hexdigest() != cat[rel]["sha256"]:
                raise ValueError("changed package input: " + rel)
            catname = rel.split("/")[0]
            if z is None or group != catname or z.fp.tell() + len(b) > part_mib * 1024**2:
                if z:
                    z.close()
                num = num + 1 if group == catname else 1
                group = catname
                filename = f"MU-Remodel-{group}-{num:02}.zip"
                archives.append({"file": filename, "assets": 0})
                z = zipfile.ZipFile(out / filename, "x", zipfile.ZIP_DEFLATED, compresslevel=1)
            bind = (
                rig
                if key(rel).startswith("player/") and key(rel) != key(rigrel) and rel.lower().endswith(".bmd")
                else b""
            )
            target = "Data/HDCache/Rebuilt-v1/" + key(rel) + ".mhd"
            z.writestr(target, record(rel, a, b, bind, dim))
            archives[-1]["assets"] += 1
    finally:
        if z:
            z.close()
    for ar in archives:
        p = out / ar["file"]
        ar.update(bytes=p.stat().st_size, sha256=hashlib.file_digest(p.open("rb"), "sha256").hexdigest())
    (out / "manifest.json").write_text(json.dumps(archives, indent=2) + "\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for n in ("data", "run", "out"):
        p.add_argument("--" + n, required=True, type=Path)
    p.add_argument("--part-mib", type=int, default=160)
    a = p.parse_args()
    if not 16 <= a.part_mib <= 500:
        p.error("part size must be between 16 and 500 MiB")
    package(a.data, a.run, a.out, a.part_mib)
