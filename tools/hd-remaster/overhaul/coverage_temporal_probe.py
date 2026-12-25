#!/usr/bin/env python3
"""Read-only temporal diagnostics for Object8/wt00..wt31 (never product qualification).

Stock frames, supplied guide images, and supplied encoded candidates are reported
separately. A distinct guide hash is not a generation receipt. This tool never
writes an overlay, certifies provenance, publishes a package, or counts work.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path

import numpy as np
from PIL import Image

import coverage_inventory
import retouch
import textures

FRAME_COUNT = 32
NATIVE_SIDE = 64
# Preliminary conservative bounds: no extra phase slip, no low-frequency
# flicker, and no abrupt new high-frequency residual between edited frames.
MAE_DRIFT = 1.0
P95_DRIFT = 3.0
CORRELATION_LOSS = 0.01
MIN_SOURCE_FRAME_CORRELATION = 0.90
HIGH_FREQUENCY_P95_CEILING = 10.0
GUIDE_MAX_BYTES = 64 * 1024 * 1024
MAX_GUIDE_SIDE = 2048
MAX_ENCODED_SIDE = 1024


@dataclass(frozen=True)
class Frame:
    path: str
    binary_sha256: str
    rgb: np.ndarray

    @property
    def pixels_sha256(self):
        return sha256(self.rgb.tobytes()).hexdigest()


def numbered_inputs(folder, suffix):
    folder = Path(folder)
    if not folder.is_dir() or folder.is_symlink():
        raise ValueError(f"untrusted/nonexistent frame folder: {folder}")
    folder = folder.resolve()
    candidates = {}
    for path in sorted(folder.iterdir()):
        key = path.name.casefold()
        if not key.startswith("wt") or not key.endswith(suffix):
            continue
        if key in candidates:
            raise ValueError(f"casefold frame collision: {key}")
        if path.is_symlink() or not path.is_file():
            raise ValueError(f"linked/non-file frame: {path.name}")
        candidates[key] = path
    expected = [f"wt{i:02d}{suffix}" for i in range(FRAME_COUNT)]
    if set(candidates) != set(expected):
        missing = sorted(set(expected) - set(candidates))
        extra = sorted(set(candidates) - set(expected))
        raise ValueError(f"frame family must be exactly {FRAME_COUNT}; {missing=}, {extra=}")
    return [candidates[name] for name in expected]


def native_accurate(payload, size):
    """HD GlobalBitmap.cpp passes TJFLAG_ACCURATEDCT for rebuilt OZJ."""
    return retouch.native_read_jpeg(payload, size, hd=True)


def read_packed(paths, *, stock):
    frames, payloads, pillow_rgb = [], [], []
    for path in paths:
        payload = textures._read(path)
        decoded = textures._decode(payload, ".ozj")
        width, height = decoded.size
        if width != height or width % NATIVE_SIDE or width > MAX_ENCODED_SIDE:
            raise ValueError("incorrect installed frame rectangle; expected 64N×64N, capped at 1024")
        native_decoder = retouch.native_read_jpeg if stock else native_accurate
        rgb = native_decoder(payload, decoded.size)
        frames.append(Frame(path.name, sha256(payload).hexdigest(), rgb))
        payloads.append(payload)
        pillow_rgb.append(np.asarray(decoded))
    return frames, payloads, pillow_rgb


def read_guides(paths):
    frames = []
    for path in paths:
        with path.open("rb") as stream:
            payload = stream.read(GUIDE_MAX_BYTES + 1)
        if len(payload) > GUIDE_MAX_BYTES:
            raise ValueError("guide PNG exceeds byte budget")
        with Image.open(BytesIO(payload), formats=("PNG",)) as image:
            if image.width != image.height or not NATIVE_SIDE <= image.width <= MAX_GUIDE_SIDE:
                raise ValueError("guide must be one square 64..2048 PNG with no crop or inferred registration")
            if getattr(image, "n_frames", 1) != 1:
                raise ValueError("one independent guide file per original frame is required")
            frames.append(Frame(path.name, sha256(payload).hexdigest(), np.asarray(image.convert("RGB"))))
    return frames


def require_group(frames, *, stock=False):
    if len(frames) != FRAME_COUNT:
        raise ValueError("partial animated family")
    shapes = {f.rgb.shape for f in frames}
    if len(shapes) != 1:
        raise ValueError("animated family mixes rectangle sizes/scales")
    if stock and shapes != {(NATIVE_SIDE, NATIVE_SIDE, 3)}:
        raise ValueError("stock frame size drifted from 64×64 RGB")
    if len({f.binary_sha256 for f in frames}) != FRAME_COUNT or len({f.pixels_sha256 for f in frames}) != FRAME_COUNT:
        raise ValueError("animated family contains duplicated frame bytes or pixels")
    return frames[0].rgb.shape[0]


def low_resolution(rgb):
    im = Image.fromarray(rgb)
    return np.asarray(im.resize((NATIVE_SIDE, NATIVE_SIDE), Image.Resampling.BOX))


def relative_phase(a, b):
    lumas = [np.asarray(Image.fromarray(x).convert("L"), dtype=np.float64) for x in (a, b)]
    a, b = [x - x.mean() for x in lumas]
    norms = np.linalg.norm(a) * np.linalg.norm(b)
    if not norms:
        raise ValueError("flat frame has no measurable phase")
    corr = np.fft.ifft2(np.fft.fft2(b) * np.conj(np.fft.fft2(a))).real / norms
    y, x = np.unravel_index(np.argmax(corr), corr.shape)
    phase = [int((i + NATIVE_SIDE // 2) % NATIVE_SIDE - NATIVE_SIDE // 2) for i in (x, y)]
    return phase, float(corr[0, 0])


def step_metrics(a, b):
    phase, corr = relative_phase(a, b)
    abs_step = np.abs(a.astype(np.int16) - b)
    return {"rgb_mae": float(abs_step.mean()), "rgb_p95": float(np.percentile(abs_step, 95)),
            "phase_xy": phase, "zero_shift_correlation": corr}


def transitions(images):
    return [step_metrics(img, images[(i + 1) % len(images)]) for i, img in enumerate(images)]


def transition_issues(stock, comparison, compared_to_stock):
    issues = []
    for i, (base, actual, alignment) in enumerate(zip(stock, comparison, compared_to_stock, strict=True)):
        # Include the wrap adjacency 31→00. A high correlation at a shifted
        # peak is not equivalent to preserved original flow.
        if base["phase_xy"] != [0, 0] or actual["phase_xy"] != base["phase_xy"] or alignment[0] != [0, 0]:
            issues.append(f"frame/transition {i:02d}: circular phase changed")
        if alignment[1] < MIN_SOURCE_FRAME_CORRELATION:
            issues.append(f"frame {i:02d}: low source correlation")
        if abs(actual["rgb_mae"] - base["rgb_mae"]) > MAE_DRIFT:
            issues.append(f"transition {i:02d}: low-frequency speed changed")
        if abs(actual["rgb_p95"] - base["rgb_p95"]) > P95_DRIFT:
            issues.append(f"transition {i:02d}: transition tail changed")
        if actual["zero_shift_correlation"] < base["zero_shift_correlation"] - CORRELATION_LOSS:
            issues.append(f"transition {i:02d}: adjacent frame correlation regressed")
    return issues


def chromatic_changes(rgb, low):
    smooth = Image.fromarray(low).resize((rgb.shape[1], rgb.shape[0]), Image.Resampling.BICUBIC)
    return rgb.astype(np.int16) - np.asarray(smooth)


def validate_spatial(source, frames, payloads, pillow_rgb, scale):
    issues, evidence, black_total = [], [], 0
    for i, (stock, frame, payload, pillow) in enumerate(zip(source, frames, payloads, pillow_rgb, strict=True)):
        fast = retouch.native_read_jpeg(payload, (frame.rgb.shape[1], frame.rgb.shape[0]))
        decodes = {"pillow": pillow, "native_fast": fast, "native_hd_accurate": frame.rgb}
        gates = {name: tuple(map(int, retouch.seam_error(pixels))) for name, pixels in decodes.items()}
        if any(pair != (0, 0) for pair in gates.values()):
            issues.append(f"frame {i:02d}: nonzero periodic spatial seam")
        stock_image = Image.fromarray(stock.rgb)
        black = retouch.black_mask(stock_image, scale)
        black_peaks = {name: int(pixels[black].max()) if black.any() else None for name, pixels in decodes.items()}
        black_total += int(black.sum())
        if any(peak not in (None, 0) for peak in black_peaks.values()):
            issues.append(f"frame {i:02d}: source black background polluted")
        evidence.append({"frame": i, "seams_c0_c1": gates, "source_dark_mask_pixels": int(black.sum()),
                         "postdecode_mask_rgb_peak": black_peaks})
    return evidence, issues, black_total


def frame_metadata(frames):
    return [dict(frame=i, relative_name=f.path, bytes_sha256=f.binary_sha256, pixels_sha256=f.pixels_sha256)
            for i, f in enumerate(frames)]


def compare_group(stock, frames, stock_steps):
    lows = [low_resolution(f.rgb) for f in frames]
    alignment = [relative_phase(s.rgb, low) for s, low in zip(stock, lows, strict=True)]
    steps = transitions(lows)
    issues = transition_issues(stock_steps, steps, alignment)
    initial = chromatic_changes(frames[0].rgb, lows[0])
    previous = initial
    ripple = []
    for frame, low in zip(frames[1:], lows[1:], strict=True):
        current = chromatic_changes(frame.rgb, low)
        ripple.append(float(np.percentile(np.abs(current - previous), 95)))
        previous = current
    ripple.append(float(np.percentile(np.abs(initial - previous), 95)))
    issues += [f"transition {i:02d}: high-frequency residual brightness changes"
               for i, score in enumerate(ripple) if score > HIGH_FREQUENCY_P95_CEILING]
    return {"frames": frame_metadata(frames), "transitions": steps, "alignment": alignment,
            "high_frequency_delta_p95": ripple, "issues": issues}


def report(data, guides=None, encoded=None):
    stock, _, stock_pillow = read_packed(numbered_inputs(data / "Object8", ".ozj"), stock=True)
    side = require_group(stock, stock=True)
    stock_steps = transitions([f.rgb for f in stock])
    rows = frame_metadata(stock)
    for row, frame, pillow in zip(rows, stock, stock_pillow, strict=True):
        row["spatial_c0_c1_stock_fast"] = tuple(map(int, retouch.seam_error(frame.rgb)))
        row["stock_dark_pixels"] = int(retouch.black_mask(Image.fromarray(frame.rgb), 1).sum())
        strict = np.zeros((side, side), bool)
        strict[1:-1, 1:-1] = True
        # Reuse the existing native source-energy diagnostic, no fake guide.
        row["source_only_registration_candidate"] = coverage_inventory.registration_possible(
            Image.fromarray(pillow), strict
        )
    out = {
        "mode": "diagnostic-only",
        "generation_provenance_asserted": False,
        "counts_as_delivered_coverage": False,
        "source": {"frames": rows, "transitions": stock_steps, "closing_transition": "31->00"},
    }
    if guides is not None:
        group = read_guides(numbered_inputs(guides, ".png"))
        require_group(group)
        out["unverified_supplied_guides"] = compare_group(stock, group, stock_steps)
    if encoded is not None:
        group, payloads, pillow = read_packed(numbered_inputs(encoded, ".ozj"), stock=False)
        encoded_side = require_group(group)
        factor = encoded_side // NATIVE_SIDE
        if factor not in (2, 4, 8, 16):
            raise ValueError("encoded frames must use a uniform native power-of-two HD scale")
        box = compare_group(stock, group, stock_steps)
        evidence, issues, black_total = validate_spatial(stock, group, payloads, pillow, factor)
        box.update(spatial=evidence, source_dark_mask_total=black_total, scale=factor)
        box["issues"].extend(issues)
        out["unverified_encoded_candidates"] = box
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, required=True, help="original Data directory")
    parser.add_argument("--guides", type=Path, help="separate folder with wt00..wt31.png")
    parser.add_argument("--encoded", type=Path, help="separate folder with raw wt00..wt31.ozj candidates")
    args = parser.parse_args(argv)
    try:
        guides = args.guides.resolve() if args.guides is not None else None
        encoded = args.encoded.resolve() if args.encoded is not None else None
        out = report(args.data.resolve(), guides, encoded)
    except (ValueError, OSError) as error:
        parser.error(str(error))
    print(json.dumps(out, indent=2, ensure_ascii=False))
    return 1 if any(v.get("issues") for v in out.values() if isinstance(v, dict)) else 0


if __name__ == "__main__":
    raise SystemExit(main())
