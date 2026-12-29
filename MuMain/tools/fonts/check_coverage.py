#!/usr/bin/env python3
"""No third-party modules: verify real decoded localization strings against actual packed maps."""
import argparse
from hashlib import sha256
from pathlib import Path
import struct
import unicodedata
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[3]
ASSETS = ROOT / "MuMain/resources/gamefonts/assets/mu-ui"
LOCALES = set("en de es fr id ja ko pl pt ru tl uk vi zh-CN zh-TW".split())

def load():
    meta = dict(line.split("=", 1) for line in (ASSETS/"manifest.txt").read_text().splitlines() if "=" in line)
    files = sorted(ASSETS.glob("mu-grid-*.muf"))
    data = b"".join(p.read_bytes() for p in files)
    assert len(files) == int(meta["parts"]) and len(data) == int(meta["bytes"]) and sha256(data).hexdigest()==meta["sha256"]
    magic,n,j,t,poolsz=struct.unpack_from("<4s4I",data)
    assert magic==b"MUF1" and b"SIL OPEN FONT LICENSE" in data[20+8*(n+j+t)+poolsz:]
    start = 20
    maps = []
    for count in [n,j,t]:
        m = dict(struct.iter_unpack("<II", data[start:start + 8 * count]))
        start += 8 * count
        assert len(m)==count
        for cp,d in m.items():
            assert cp<=0x10ffff and (d&0xffffff)+(32 if d&0x1000000 else 16)<=poolsz
        maps.append(m)
    return maps

def check(folder, single=None):
    common,jp,tc=load()
    groups={}
    for p in sorted(folder.glob("*.resx")):
        scope,locale,_=p.name.split(".")
        effective={}
        if locale!="en":
            en=folder/f"{scope}.en.resx"
            if en.exists():
                effective.update({n.attrib["name"]:n.findtext("value","") for n in ET.parse(en).iterfind(".//data")})
        effective.update({n.attrib["name"]:n.findtext("value","") for n in ET.parse(p).iterfind(".//data") if n.findtext("value")})
        target=groups.setdefault(locale,set())
        for value in effective.values():
            target.update(ord(c) for c in value if not unicodedata.category(c).startswith("C"))
    assert groups.keys()==LOCALES,sorted(groups)
    total = set()
    errors = []
    for locale, points in sorted(groups.items()):
        if single and single!=locale: continue
        total |= points
        if locale == "ja":
            regional = jp
        elif locale == "zh-TW":
            regional = tc
        else:
            regional = {}
        missing=sorted(c for c in points if c not in common and c not in regional)
        print(f"{locale}: {len(points)-len(missing)}/{len(points)} visible code points")
        errors += missing
    assert not errors, [f"U+{c:04X}" for c in errors]
    print(f"Union: {len(total)}. Default base: {len(common)}; JP: {len(jp)} and TC: {len(tc)} overrides.")
if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--locales", type=Path, default=ROOT / "MuMain/src/Localization")
    parser.add_argument("--language", choices=sorted(LOCALES))
    a = parser.parse_args()
    check(a.locales, a.language)
