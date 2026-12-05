"""Measure the login art and version ink in the original framebuffer PNGs.

Uses the exact original opaque source texels rather than guessing from the
background or from the CWin hit dimensions. Requires Pillow, NumPy and SciPy.
"""

import argparse
from pathlib import Path
import struct

import numpy as np
from PIL import Image
from scipy.optimize import differential_evolution


SCREEN_SIZES = ((1920, 1080), (2560, 1440))


def opaque_texture_samples(texture):
    raw = texture.read_bytes()
    width, height, bits = struct.unpack_from("<HHB", raw, 16)
    if (width, height, bits) != (329, 245, 32):
        raise ValueError("expected the original 329x245 BGRA login asset")
    pixels = np.array(Image.frombytes("RGBA", (width, height), raw[22:22 + width * height * 4],
                                      "raw", "BGRA", 0, -1))
    rows, cols = np.nonzero(pixels[:, :, 3] == 255)
    # Edges and the decorated title are clear of the labels and input cursor.
    use = ((rows < 47) | (cols < 14) | (cols > width - 14)) & ((rows % 2 == 0) & (cols % 2 == 0))
    rows, cols = rows[use], cols[use]
    return cols / (width - 1), rows / (height - 1), pixels[rows, cols, :3].astype(np.float32)


def measure_panel(frame, texture, variant):
    image_h, image_w, _ = frame.shape
    device_scale = image_h / 480
    panel_w = 329 * (image_w / 640 if variant == "baseline" else device_scale)
    panel_h = 245 * device_scale
    expected = ((image_w - panel_w) / 2, (image_h - panel_h) / 2, panel_w, panel_h)
    u, v, expected_rgb = texture

    def error(rect):
        x, y, width, height = rect
        cols = np.floor(x + u * width).astype(np.intp)
        rows = np.floor(y + v * height).astype(np.intp)
        return np.abs(expected_rgb - frame[rows, cols]).mean()

    fit = differential_evolution(error, [(v - 5, v + 5) for v in expected],
                                 seed=23, popsize=14, tol=0.0001)
    if fit.fun > 2:
        raise AssertionError(f"the expected original login panel was not found (RGB MAE {fit.fun:.2f})")
    return fit.x, fit.fun


def measure_version_ink(frame, variant):
    image_h, image_w, _ = frame.shape
    footer_top = image_h - int((12 if variant == "baseline" else 17) * image_h / 480)
    footer_end = image_h if variant == "baseline" else image_h - int(4 * image_h / 480)
    version = frame[footer_top:footer_end, :round(70 * image_w / 640)]
    rows, cols = np.nonzero((version.min(axis=2) > 145) & (np.ptp(version, axis=2) < 16))
    if not cols.size:
        raise AssertionError("the version label has no visible high-contrast ink")
    left, bottom = int(cols.min()), image_h - footer_top - int(rows.max()) - 1
    if variant == "candidate" and (left < 12 or bottom < 8):
        raise AssertionError(f"version text touches the viewport edge: left {left}, bottom {bottom}")
    return left, bottom


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path)
    parser.add_argument("frames", type=Path)
    parser.add_argument("--variant", choices=("baseline", "candidate"), action="append")
    args = parser.parse_args()
    texture = opaque_texture_samples(args.data / "Interface" / "login_back.OZT")
    for width, height in SCREEN_SIZES:
        for variant in args.variant or ("baseline", "candidate"):
            file = args.frames / f"{variant}-login-{width}x{height}.png"
            frame = np.array(Image.open(file).convert("RGB"), dtype=np.float32)
            (_, _, panel_w, panel_h), mae = measure_panel(frame, texture, variant)
            left, bottom = measure_version_ink(frame, variant)
            print(f"{file.name}: panel {panel_w:.1f}x{panel_h:.1f} "
                  f"({panel_w/panel_h:.3f}:1), RGB MAE {mae:.2f}; version left={left}, bottom={bottom} px")


if __name__ == "__main__":
    main()
