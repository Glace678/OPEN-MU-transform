#!/usr/bin/env python3
"""Reproduce MU Grid 16 from compiled GNU Unifont 17.0.04 releases, never OS fonts.
Normal game builds use the checked-in output and require no download or Python.
Run with the release files and OFL-1.1.txt in --inputs. See docs/game-ui-pixel-font.zh-CN.md.
"""
import argparse
import gzip
import hashlib
import io
from pathlib import Path
import struct

VERSION = "17.0.04"
CHECKSUMS = {
    "unifont": "e808096f98ff04294f0d49452cad51964e2930b7be046ac8e1efadc46b2bab0f",
    "unifont_upper": "12b2cc9c6e1bc62ba110c08ef48f924bb6b47208dd0145c3e74114be946c18a6",
    "unifont_jp": "a6195f525d998d883ed18aeba48bbbc281648ed41fd57b3c87af62e25b4158a1",
    "unifont_t": "252e2c92e906ece4a0a583e0b025b4b2ad83664b740e38f3789c3f3124496e2f",
}
COPYRIGHT = ("Copyright © 1998-2026 Roman Czyborra, Paul Hardy, Qianqian Fang, Andrew Miller, "
             "Johnnie Weaver, David Corbett, Ælla Chiana Moskopp, Rebecca Bettencourt, Ho-Seok Ee, et al.")
NOTICE = ("MU Grid 16. A pixel-font repack of GNU Unifont " + VERSION + ".\n" + COPYRIGHT +
          "\nThe font and its derivatives in this game are licensed under SIL Open Font License 1.1.\n"
          "Compilation, regional deltas and the Android launcher subset are modifications, "
          "not a new original typeface or an endorsement. https://unifoundry.com/unifont/\n")
ROOT = Path(__file__).resolve().parents[3]
ASSETS = ROOT / "MuMain/resources/gamefonts/assets/mu-ui"

def verified(file, want):
    content = file.read_bytes()
    if hashlib.sha256(content).hexdigest() != want:
        raise SystemExit(f"Unverified input: {file}")
    return content

def source(directory, name):
    raw = verified(directory / f"{name}-{VERSION}.hex.gz", CHECKSUMS[name])
    return {int(key, 16): bytes.fromhex(value) for key, value in
            (l.split(":") for l in gzip.decompress(raw).decode("ascii").splitlines())}

def make_atlas(base, jp, tw, combining, license_text):
    # Three sorted directories share deduplicated bitmaps. Each pixel row is MSB first.
    # Desc: 24-bit byte offset, wide / combining bits, relative overlay x in bits 26..30.
    offsets, pool, tables = {}, bytearray(), []
    for i, face in enumerate([base, jp, tw]):
        table = bytearray()
        for cp, pixels in sorted(face.items()):
            if i and base.get(cp) == pixels:
                continue
            assert len(pixels) in (16, 32)
            if pixels not in offsets:
                offsets[pixels] = len(pool)
                pool += pixels
            offset = offsets[pixels]
            assert offset < (1 << 24)
            mark, shift = cp in combining, -combining.get(cp, 0)
            assert 0 <= shift < 32
            descriptor = offset | ((len(pixels) == 32) << 24) | (mark << 25) | (shift << 26)
            table += struct.pack("<II", cp, descriptor)
        tables.append(table)
    header = struct.pack("<4s4I", b"MUF1", *(len(t) // 8 for t in tables), len(pool))
    # The copyright and license travel even in a single-file executable.
    return header + b"".join(tables) + pool + (NOTICE + "\n" + license_text).encode()

def launcher_font(base):
    # Native Android bootstrap/settings views, not the in-game renderer. Include every visible
    # UI resource and authored launcher string plus whole Latin, Cyrillic, kana and Hangul ranges.
    # Android fontTools is a packaging-only dependency; it is never loaded by the game.
    import xml.etree.ElementTree as ET
    from fontTools.fontBuilder import FontBuilder
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    android = ROOT / "OpenMU-Android/game-app/src/main"
    repertoire = set(range(0x20, 0x530)) | set(range(0x1e00, 0x2000)) | set(range(0x2000, 0x2310))
    repertoire |= set(range(0x3000, 0x3100)) | set(range(0xac00, 0xd7a4)) | {0xfffd}
    for p in (ROOT / "MuMain/src/Localization").glob("*.resx"):
        for v in ET.parse(p).iterfind(".//data/value"):
            repertoire.update(map(ord, v.text or ""))
    for p in (android / "java/net/munique/openmu/game").glob("*.java"):
        repertoire.update(map(ord, p.read_text()))
    for p in (android / "res").rglob("*.xml"):
        repertoire.update(map(ord, p.read_text()))
    cps = sorted(cp for cp in repertoire if cp in base and cp >= 0x20)
    cmap = {cp: f"u{cp:04X}" for cp in cps}
    glyphs, hmx = {}, {}
    # Make row-runs into rectangles, merging vertically contiguous identical runs first.
    def glyph(bitmap):
        width = len(bitmap) // 2
        rows = [int.from_bytes(bitmap[y * (width//8):(y+1) * (width//8)], "big") for y in range(16)] + [0]
        pen = TTGlyphPen(None)
        active = {}
        for y, bits in enumerate(rows):
            x, runs = 0, set()
            while x < width:
                if bits & (1 << (width-1-x)):
                    left = x
                    while x < width and bits & (1 << (width-1-x)):
                        x += 1
                    runs.add((left,x))
                else:
                    x += 1
            for (l,r), top in list(active.items()):
                if (l,r) not in runs:
                    a,b,c,d = l*64,(14-top)*64,r*64,(14-y)*64
                    pen.moveTo((a, b))
                    pen.lineTo((c, b))
                    pen.lineTo((c, d))
                    pen.lineTo((a, d))
                    pen.closePath()
                    del active[(l,r)]
            for key in runs:
                active.setdefault(key,y)
        return pen.glyph()
    for key, pixels in [(".notdef", base[0xfffd])] + [(cmap[c],base[c]) for c in cps]:
        glyphs[key] = glyph(pixels)
        if len(glyphs[key].coordinates):
            left = min(p[0] for p in glyphs[key].coordinates)
        else:
            left = 0
        hmx[key] = (len(pixels)//2*64, left)
    fb = FontBuilder(1024, isTTF=True)
    fb.setupGlyphOrder([".notdef"] + list(cmap.values()))
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics(hmx)
    fb.setupHorizontalHeader(ascent=896,descent=-128)
    fb.setupNameTable({"familyName":"MU Grid 16 Launcher","styleName":"Regular",
                       "psName":"MUGrid16Launcher-Regular","fullName":"MU Grid 16 Launcher Regular",
                       "uniqueFontIdentifier":"MU Grid 16 Launcher 1.0","copyright":COPYRIGHT,
                       "licenseDescription":"SIL Open Font License 1.1","licenseInfoURL":"https://openfontlicense.org/"})
    fb.setupOS2(sTypoAscender=896,sTypoDescender=-128,usWinAscent=896,usWinDescent=128)
    fb.setupPost(keepGlyphNames=False)
    fb.setupMaxp()
    fb.font["head"].created = fb.font["head"].modified = 3850000000
    fb.font.recalcTimestamp = False
    buf = io.BytesIO()
    fb.save(buf)
    return buf.getvalue()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inputs", type=Path, required=True)
    args = parser.parse_args()
    directory = args.inputs
    base = source(directory,"unifont")
    for k,v in source(directory,"unifont_upper").items():
        if k > 0xffff: base[k] = v
    marks = verified(directory / f"unifont-combining-{VERSION}.txt",
                     "ad1daa3a881bdc064a0e14636ab7f1104f57e6b9e7901fc2a23a51afef7eeaea").decode().splitlines()
    combining = {int(k,16):int(v) for k,v in (l.split(":") for l in marks if l)}
    license_text = verified(directory / "OFL-1.1.txt",
                   "869692af094c57fb7258c57fe26820c759319603321d0ffeb278de3651763ded").decode()
    atlas = make_atlas(base,source(directory,"unifont_jp"),source(directory,"unifont_t"),combining,license_text)
    # Split at fixed offsets, so package tools can carry bounded blobs and loss is detectable.
    # Native CMake combines these byte-for-byte into a single embedded resource.
    split = 512*1024
    ASSETS.mkdir(parents=True,exist_ok=True)
    for i,n in enumerate(range(0,len(atlas),split)):
        (ASSETS/f"mu-grid-{i:02d}.muf").write_bytes(atlas[n:n+split])
    (ASSETS/"manifest.txt").write_text(f"MU Grid 16\nbytes={len(atlas)}\nparts={(len(atlas)+split-1)//split}\n"
                                     f"sha256={hashlib.sha256(atlas).hexdigest()}\n",encoding="ascii")
    (ASSETS/"OFL.txt").write_text(license_text,encoding="utf8")
    (ASSETS/"NOTICE.txt").write_text(NOTICE,encoding="utf8")
    ttf = ROOT / "OpenMU-Android/game-app/src/main/res/font/mu_grid_16.ttf"
    ttf.parent.mkdir(parents=True, exist_ok=True)
    ttf.write_bytes(launcher_font(base))
    print((ASSETS/"manifest.txt").read_text(), "Android view font:",ttf.stat().st_size)

if __name__ == "__main__":
    main()
