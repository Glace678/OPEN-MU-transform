#!/usr/bin/env python3
"""Package unmodified, licensed TTC/TTF files; only needed when updating the fonts."""
import argparse
from hashlib import sha256
from pathlib import Path

CHUNK = 512 * 1024
OUTPUT = Path(__file__).resolve().parents[2] / "resources/gamefonts/assets/mu-ui"
p = argparse.ArgumentParser(description=__doc__)
p.add_argument("noto_cjk", type=Path, help="directory with original NotoSansCJK-{Regular,Bold}.ttc v2.004")
p.add_argument("liberation", type=Path, help="directory with LiberationSans-{Regular,Bold}.ttf v2.1.5")
args = p.parse_args()
rows, parts = [], []
for group, folder, filename in [
    ("cjk-regular", args.noto_cjk, "NotoSansCJK-Regular.ttc"),
    ("cjk-bold", args.noto_cjk, "NotoSansCJK-Bold.ttc"),
    ("latin-regular", args.liberation, "LiberationSans-Regular.ttf"),
    ("latin-bold", args.liberation, "LiberationSans-Bold.ttf"),
]:
    payload = (folder / filename).read_bytes()
    for outdated in OUTPUT.glob(f"{group}-*.ufp"):
        outdated.unlink()
    for n in range(0, len(payload), CHUNK):
        path = OUTPUT / f"{group}-{n // CHUNK:02d}.ufp"
        fragment = payload[n:n + CHUNK]
        path.write_bytes(fragment)
        parts.append(f"{sha256(fragment).hexdigest()}  {path.name}\n")
    rows.append(f"{group} {len(payload)} {sha256(payload).hexdigest()} {filename}\n")
(OUTPUT / "outlines.txt").write_text("".join(rows), encoding="utf-8")
(OUTPUT / "outline-parts.sha256").write_text("".join(parts), encoding="utf-8")
