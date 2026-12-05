"""Render actual game UI and compare its pre-swap screenshot. Requires the opt-in native Main and Pillow.

A temporary 256x64 blank OZT provides the writable glyph surface only. Every glyph,
label, composite, hit test, dropdown, slider and JPEG goes through the shipped engine.
No external MU models or proprietary scene textures are required.
"""
import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat

SIZES = ((800, 600), (1024, 768), (1280, 720), (1920, 1080), (2560, 1440), (3840, 2160), (3440, 1440))
LOCALES = "zh-CN zh-TW de en es fr id ja ko pl pt ru tl uk vi".split()
PAGES = "display dropdown interface drag bindings picker help help-2 help-3 tutorial".split()


def check(exe, w, h, locale, keep):
    with tempfile.TemporaryDirectory(prefix="mu-ui-") as temp:
        work = Path(temp)
        cfg = work / "config.ini"
        cfg.write_text(f"[Window]\nWidth={w}\nHeight={h}\nWindowed=1\n[UI]\nLocale={locale}\n"
                       "[Audio]\nMusicVolume=0\nSoundVolume=0\n", encoding="utf-8")
        (work / "Scratch.OZT").write_bytes(bytes(16) + struct.pack("<hhBB", 256, 64, 32, 0) + bytes(256 * 64 * 4))
        env = {**os.environ, "MU_OPTIONS_RENDER_PROOF": "1", "MU_CONFIG_FILE": str(cfg)}
        stress = (locale, w, h) == ("zh-CN", 2560, 1440)
        if stress:
            env["MU_OPTIONS_DRAG_STRESS"] = "1"
        run = subprocess.run([str(exe)], env=env, cwd=work, capture_output=True, timeout=60)
        if run.returncode:
            raise RuntimeError(f"client {run.returncode}: {run.stderr.decode(errors='replace')[-2000:]}")
        def panel_x(x):
            scale = min(w / 640, h / 480)
            return round((w - 640 * scale) * 0.5 + x * scale)

        previous = None
        locale_ink = None
        for name in PAGES:
            with Image.open(work / f"{name}.ppm") as source:
                assert source.size == (w, h), (name, source.size, (w, h))
                # Count actual pixels significantly brighter than dark panels and the scene clear color.
                # Empty frames, missing glyph passes or an unchanged tab cannot pass all three checks.
                rect = (panel_x(100), 15*h//480, panel_x(540), 414*h//480)
                page = source.crop(rect)
                colors = page.convert("L").histogram()
                assert sum(colors[145:]) > w*h*0.001, (name, "no foreground")
                if previous is not None:
                    assert ImageChops.difference(page, previous).getbbox(), (name, "unchanged")
                previous = page.copy()
                if name == "display":
                    # Only glyphs occur inside the title; decorative frame lines cannot satisfy this check.
                    title = source.crop((panel_x(130), 23*h//480, panel_x(510), 41*h//480)).convert("L")
                    assert sum(title.histogram()[145:]) > 0, (locale, "missing title ink")
                    if w == 1280:
                        # Exclude live diagnostics, resolution values and the pointer. Identical titles alone
                        # are valid across languages; four tab labels and six row labels must not all match.
                        fields = source.crop((panel_x(123), 88*h//480, panel_x(319), 226*h//480))
                        locale_ink = hashlib.sha256(fields.tobytes()).hexdigest()
                with Image.open(work / f"{name}.jpg") as jpeg:
                    assert jpeg.size == (w, h)
                    rms = ImageStat.Stat(ImageChops.difference(source, jpeg.convert("RGB"))).rms
                    assert max(rms) < 6, (locale, w, h, name, rms)
                if keep:
                    keep.mkdir(parents=True, exist_ok=True)
                    source.save(keep / f"{locale}-{w}x{h}-{name}.png")
        print(f"{locale} {w}x{h}: {len(PAGES)} real UI states and JPEGs matched", flush=True)
        if stress:
            print("  192 consecutive pointer-speed/vibration drag frames: static labels pixel-identical, config unchanged until release", flush=True)
        return locale_ink


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path)
    parser.add_argument("--full", action="store_true", help="all seven sizes in all fifteen locales")
    parser.add_argument("--keep", type=Path, help="save representative zh-CN 1440p PNGs")
    args = parser.parse_args()
    locales_seen = {}
    for locale in LOCALES if args.full else ["zh-CN"]:
        for w, h in SIZES if args.full else [(2560, 1440)]:
            digest = check(args.client.resolve(), w, h, locale,
                           args.keep if (locale, w, h) == ("zh-CN", 2560, 1440) else None)
            if digest:
                assert digest not in locales_seen, (locale, "identical localized labels to", locales_seen.get(digest))
                locales_seen[digest] = locale
