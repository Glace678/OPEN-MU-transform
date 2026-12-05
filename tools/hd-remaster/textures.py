"""Deterministic, CPU-only remastering of MU's original OZJ/OZT textures.

RGB is interpolated in legacy sRGB space; the game uploads non-sRGB RGBA8.
No model inference, texture synthesis, recoloring, or changes to UVs.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import os
from pathlib import Path
import struct
import tempfile

import numpy as np
from PIL import Image, UnidentifiedImageError
from PIL.JpegImagePlugin import get_sampling

MAX_SIDE = 4096
MAX_FILE = MAX_SIDE * MAX_SIDE * 4 + (1 << 20)
JPEG_QUALITY = 96  # Above requirement; avoid extreme Q98+ with legacy fast IDCT.
RESAMPLE = Image.Resampling


class TextureError(ValueError):
    """Invalid container, incompatible geometry, or failed fidelity checks."""


def _size(width: int, height: int) -> tuple[int, int]:
    if not (1 <= width <= MAX_SIDE and 1 <= height <= MAX_SIDE):
        raise TextureError(f"unsupported dimensions {width}x{height}")
    return width, height


def _read(path: Path) -> bytes:
    with path.open("rb") as stream:
        data = stream.read(MAX_FILE + 1)
    if len(data) > MAX_FILE:
        raise TextureError("file exceeds the 4096² texture payload budget")
    return data


def _decode(data: bytes, ext: str, *, canonical=False) -> Image.Image:
    if ext == ".ozj":
        if len(data) <= 24 or data[24:27] != b"\xff\xd8\xff":
            raise TextureError("missing JPEG stream at OZJ offset 24")
        try:
            with Image.open(io.BytesIO(data[24:]), formats=("JPEG",)) as source:
                _size(*source.size)
                if source.mode not in ("RGB", "L"):
                    raise TextureError(f"unsupported JPEG mode {source.mode}")
                if canonical and (source.mode != "RGB" or get_sampling(source) != 0):
                    raise TextureError("new OZJ must use RGB JPEG with 4:4:4 sampling")
                return source.convert("RGB")
        except (OSError, UnidentifiedImageError, Image.DecompressionBombError) as err:
            raise TextureError(f"invalid OZJ stream: {err}") from err
    if ext != ".ozt":
        raise TextureError(f"unsupported texture suffix {ext!r}")
    if len(data) < 22:
        raise TextureError("truncated OZT header")
    ident, color_map, kind, cmap_first, cmap_len, cmap_bits, ox, oy, width, height, bit, desc = struct.unpack_from(
        "<BBBHHBHHHHBB", data, 4
    )
    _size(width, height)
    end = 22 + width * height * 4
    if (
        ident
        or color_map
        or cmap_first
        or cmap_len
        or cmap_bits
        or kind not in (0, 2)
        or bit != 32
        or desc not in (0, 8)
    ):
        raise TextureError("OZT must be raw bottom-left 32-bit BGRA without ID or color map")
    # The client also accepts legacy zero-filled type headers, and ignores standard
    # TGA v2 extension/footer data. Never write the legacy header or any trailer.
    if len(data) != end and (len(data) < end + 26 or not data.endswith(b"TRUEVISION-XFILE.\x00")):
        raise TextureError("OZT pixel payload has wrong length")
    if canonical and (kind != 2 or desc != 8 or len(data) != end):
        raise TextureError("new OZT must be canonical raw BGRA")
    return Image.frombytes("RGBA", (width, height), data[22:end], "raw", "BGRA", 0, -1)


def decode(path: Path | str) -> Image.Image:
    """Return decoded RGB(A) in image row order, matching the engine's scanline order."""
    path = Path(path)
    return _decode(_read(path), path.suffix.lower())


def validate(path: Path | str) -> dict:
    path = Path(path)
    data = _read(path)
    image = _decode(data, path.suffix.lower())
    return {
        "size": list(image.size),
        "components": len(image.getbands()),
        "gpu_size": [_pot(side) for side in image.size],
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def _pot(value: int) -> int:
    return 1 << ((value - 1).bit_length())


def _target(size: tuple[int, int], scale: int, max_size: int) -> tuple[int, int]:
    if scale not in (2, 4):
        raise TextureError("scale must be 2 or 4")
    if max_size not in (1024, 2048, 4096):
        raise TextureError("max_size must be 1024, 2048 or 4096")
    if max(map(_pot, size)) > max_size:
        raise TextureError("source already exceeds requested GPU texture budget")
    # NPOT content must remain NPOT in the file. The loader pads each dimension
    # to POT; integer doubling preserves the content/padding ratio and aspect
    # exactly. Stretching NPOT input to POT would move existing BMD UV islands.
    while max(_pot(n * scale) for n in size) > max_size:
        scale //= 2
    return tuple(n * scale for n in size)


def _deblock(rgb: np.ndarray, amount: int) -> np.ndarray:
    """Conservative JPEG boundary smoothing, same blend for all RGB channels.

    Only tiny grid-aligned steps backed by smooth samples on both sides move.
    Hard edges and strong per-channel chromatic features are excluded.
    """
    result = rgb.copy()
    for axis in (0, 1):
        view = np.swapaxes(result, 0, axis)
        base = np.swapaxes(rgb, 0, axis)
        for boundary in range(8, len(view) - 1, 8):
            a, b, c, d = base[boundary - 2 : boundary + 2].astype(np.int16)
            gap = c - b
            magnitude = np.max(np.abs(gap), axis=1)
            roughness = np.maximum(np.max(np.abs(b - a), axis=1), np.max(np.abs(d - c), axis=1))
            allowed = (magnitude >= 2) & (magnitude <= 12) & (roughness <= 3)
            # Don't drag dark-background pixels above the black threshold.
            allowed &= (np.max(b, axis=1) > 6) & (np.max(c, axis=1) > 6)
            delta = np.sign(gap) * ((np.abs(gap) * amount + 4) // 8)
            view[boundary - 1, allowed] = (b + delta)[allowed]
            view[boundary, allowed] = (c - delta)[allowed]
    return result


def _bounded_plane(plane: np.ndarray, target: tuple[int, int], sharpen: float) -> np.ndarray:
    """Bound a small bicubic detail residual by the original local sample range."""
    im = Image.fromarray(np.ascontiguousarray(plane, dtype=np.float32))
    linear = np.asarray(im.resize(target, RESAMPLE.BILINEAR))
    if not sharpen:
        return np.array(linear)
    cubic = np.asarray(im.resize(target, RESAMPLE.BICUBIC))
    result = np.empty_like(linear)
    width, height = target
    rows, cols = plane.shape
    x = np.floor((np.arange(width) + 0.5) * cols / width - 0.5).astype(np.intp)
    x0, x1 = x.clip(0, cols - 1), (x + 1).clip(0, cols - 1)
    for begin in range(0, height, 64):
        end = min(begin + 64, height)
        y = np.floor((np.arange(begin, end) + 0.5) * rows / height - 0.5).astype(np.intp)
        y0, y1 = y.clip(0, rows - 1), (y + 1).clip(0, rows - 1)
        a = plane[y0[:, None], x0]
        b = plane[y0[:, None], x1]
        c = plane[y1[:, None], x0]
        d = plane[y1[:, None], x1]
        low = np.minimum(np.minimum(a, b), np.minimum(c, d))
        high = np.maximum(np.maximum(a, b), np.maximum(c, d))
        # A per-channel change limited to 2/255 controls aberration near saturation.
        step = np.clip((cubic[begin:end] - linear[begin:end]) * sharpen, -2.0, 2.0)
        result[begin:end] = (linear[begin:end] + step).clip(low, high)
    return result


def _bleed(rgba: np.ndarray, radius: int) -> None:
    """Nearest-front color propagation limited to fully transparent texels.

    Fixed neighbor order breaks ties deterministically. Alpha is never modified;
    this is RGB edge fill for ordinary straight-alpha GPU filtering.
    """
    filled = rgba[:, :, 3] != 0
    if not filled.any() or filled.all():
        return
    h, w = filled.shape
    for _ in range(radius):
        previous = filled.copy()
        for dy, dx in ((0, 1), (1, 0), (0, -1), (-1, 0), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            dst_y, src_y = slice(max(0, dy), min(h, h + dy)), slice(max(0, -dy), min(h, h - dy))
            dst_x, src_x = slice(max(0, dx), min(w, w + dx)), slice(max(0, -dx), min(w, w - dx))
            mask = ~filled[dst_y, dst_x] & previous[src_y, src_x]
            target = rgba[dst_y, dst_x, :3]
            source = rgba[src_y, src_x, :3]
            # Assign a compact copy first: source and destination slices can overlap.
            target[mask] = source[mask]
            filled[dst_y, dst_x] |= mask
        if np.array_equal(previous, filled):
            break


def _rgb_image(rgb: np.ndarray, target: tuple[int, int], refine: bool) -> Image.Image:
    width, height = target
    base = _deblock(rgb, 2) if refine else rgb
    result = np.empty((height, width, 3), dtype=np.uint8)
    for k in range(3):
        scaled = _bounded_plane(base[:, :, k], target, 0.30 if refine else 0)
        result[:, :, k] = np.rint(scaled).clip(0, 255).astype(np.uint8)
    # All four contributing native samples must be nearly black. Clamp only
    # there so a dark-but-legitimate edge does not get expanded or flattened.
    # A global eligibility guard avoids introducing black into near-black,
    # entirely opaque paintings with no genuinely black source pixels.
    peaks = rgb.max(axis=2)
    if int(peaks.min()) <= 1:
        bright = Image.fromarray((peaks > 3).astype(np.uint8) * 255)
        mixed = np.asarray(bright.resize(target, RESAMPLE.BILINEAR))
        result[mixed == 0] = 0
    return Image.fromarray(result)


def _rgba_image(pixels: np.ndarray, target: tuple[int, int]) -> Image.Image:
    width, height = target
    result = np.empty((height, width, 4), dtype=np.uint8)
    # Same convex interpolation for premultiplied colors and alpha. Negative
    # lobes in sharper filters would manufacture alpha coverage beyond edges.
    alpha0 = pixels[:, :, 3].astype(np.float32)
    alpha = _bounded_plane(alpha0, target, 0)
    result[:, :, 3] = np.rint(alpha).astype(np.uint8)
    for k in range(3):
        premul = _bounded_plane(pixels[:, :, k] * (alpha0 / 255.0), target, 0)
        for y in range(0, height, 64):
            band = premul[y : y + 64]
            a = alpha[y : y + 64]
            np.divide(band, a, out=band, where=a > 0)
            band[a == 0] = 0
            result[y : y + 64, :, k] = np.rint(band * 255).clip(0, 255).astype(np.uint8)
    _bleed(result, min(4, width // pixels.shape[1]))
    return Image.fromarray(result)


def _encode(image: Image.Image, original: bytes, ext: str) -> bytes:
    width, height = image.size
    if ext == ".ozj":
        stream = io.BytesIO()
        image.save(stream, "JPEG", quality=JPEG_QUALITY, subsampling=0, optimize=False, progressive=False)
        return original[:24] + stream.getvalue()
    origin = original[12:16]
    header = struct.pack("<BBBHHB", 0, 0, 2, 0, 0, 0) + origin
    header += struct.pack("<HHBB", width, height, 32, 8)
    return original[:4] + header + image.tobytes("raw", "BGRA", 0, -1)


def _quality(source: Image.Image, result: Image.Image) -> dict:
    """Post-encode budgets in native-size and HD-coordinate spaces."""
    ext_rgb = source.mode == "RGB"
    ref = np.asarray(source)
    base = np.asarray(result.resize(source.size, RESAMPLE.BOX)).astype(np.float32)
    if ext_rgb:
        weight = np.ones(ref.shape[:2], dtype=np.float32)
    else:
        weight = ref[:, :, 3].astype(np.float32) / 255.0
    diff = (base[:, :, :3] - ref[:, :, :3]) * weight[:, :, None]
    mass = max(1.0, float(weight.sum(dtype=np.float64)))
    bias = (diff.sum(axis=(0, 1), dtype=np.float64) / mass).tolist()
    mae = float(np.abs(diff).sum(dtype=np.float64) / (3 * mass))
    metric = {"native_rgb_mae": round(mae, 4), "native_rgb_bias": [round(x, 4) for x in bias]}
    # Compare RGB distribution of the actual emitted texels. For OZT, only
    # premultiplied color totals have spatially meaningful conservation: when
    # subpixels gain coverage via resampling, a straight RGB comparison would
    # falsely flag fully transparent source pixels (whose RGB is arbitrary).
    if ext_rgb and max(map(abs, bias)) > 2:
        raise TextureError(f"post-encode color balance changed: {metric}")
    if ext_rgb:
        # A JPEG boundary/contour is not interior background. Require a whole
        # fixed 5x5 neighborhood of near-black native texels before scoring.
        dark = ref.max(axis=2) <= 3
        core = dark.copy()
        dh, dw = dark.shape
        p = np.pad(dark, 2, mode="edge")
        for y in range(5):
            for x in range(5):
                core &= p[y : y + dh, x : x + dw]
        if core.any() and ref.max(axis=2).min() <= 1:
            scale = result.width // source.width
            # Contract compares decompressed pixels, not precompression colors.
            mag = np.asarray(result).max(axis=2).reshape(dh, scale, dw, scale).max(axis=(1, 3))
            peak = int(mag[core].max())
            metric["black_core_peak"] = peak
            if peak > 4:
                raise TextureError(f"JPEG black-background leak ({peak}/255)")
    else:
        before = float(ref[:, :, 3].mean(dtype=np.float64))
        hd = np.asarray(result)
        after = float(hd[:, :, 3].mean(dtype=np.float64))
        metric["alpha_coverage_drift"] = round(abs(after - before), 4)
        if abs(after - before) > 0.6:
            raise TextureError(f"alpha coverage changed ({before:.4f} -> {after:.4f})")
        source_ink = (ref[:, :, :3] * weight[:, :, None]).mean(axis=(0, 1), dtype=np.float64)
        sums = np.zeros(3, dtype=np.float64)
        for y in range(0, len(hd), 64):
            band = hd[y : y + 64]
            alpha = band[:, :, 3, None].astype(np.float32) / 255.0
            sums += (band[:, :, :3] * alpha).sum(axis=(0, 1), dtype=np.float64)
        alpha_bias = sums / (result.width * result.height) - source_ink
        metric["premultiplied_color_bias"] = [round(float(x), 4) for x in alpha_bias]
        if np.abs(alpha_bias).max() > 0.8:
            raise TextureError(f"post-encode alpha-weighted color balance changed: {metric}")
    return metric


def _atomic_write(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".texture-", delete=False) as stream:
            tmp = Path(stream.name)
            stream.write(data)
        os.replace(tmp, path)
    finally:
        if tmp is not None:
            tmp.unlink(missing_ok=True)


def remaster(src: Path | str, dst: Path | str, *, scale: int = 4, max_size: int = 4096) -> dict:
    """Write a validated copy atomically; never mutate the source file."""
    src, dst = Path(src), Path(dst)
    if src.resolve() == dst.resolve() or (dst.exists() and src.samefile(dst)):
        raise TextureError("source and output must be distinct files")
    ext = src.suffix.lower()
    if dst.suffix != src.suffix:
        raise TextureError("destination must preserve the source suffix and its case")
    data = _read(src)
    original = _decode(data, ext)
    target = _target(original.size, scale, max_size)
    record = {
        "old_size": list(original.size),
        "new_size": list(target),
        "components": len(original.getbands()),
        "gpu_size": [_pot(side) for side in target],
        "changed": target != original.size,
        "old_sha256": hashlib.sha256(data).hexdigest(),
    }
    payload = data
    if record["changed"]:
        source = np.asarray(original)
        if ext == ".ozj":
            payload, observed = _remaster_rgb(source, target, data, ext, original, record)
        else:
            payload = _encode(_rgba_image(source, target), data, ext)
            observed = _decode(payload, ext, canonical=True)
            record.update(_quality(original, observed))
            record["filter"] = "premultiplied-bilinear+transparent-edge-bleed"
        if observed.size != target or observed.mode != original.mode:
            raise TextureError("round-trip dimensions or channels differ")
    else:
        record["filter"] = "unchanged-gpu-size-budget"
    record["new_sha256"] = hashlib.sha256(payload).hexdigest()
    _atomic_write(dst, payload)
    return record


def _remaster_rgb(
    source: np.ndarray,
    target: tuple[int, int],
    data: bytes,
    ext: str,
    original: Image.Image,
    record: dict,
) -> tuple[bytes, Image.Image]:
    for refine in (True, False):
        enhanced = _rgb_image(source, target, refine)
        payload = _encode(enhanced, data, ext)
        del enhanced
        observed = _decode(payload, ext, canonical=True)
        try:
            record.update(_quality(original, observed))
        except TextureError:
            if not refine:
                raise
            del observed
            continue
        record["filter"] = "deblock+bounded-bicubic" if refine else "bilinear"
        break
    return payload, observed


if __name__ == "__main__":
    import json

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("src", type=Path)
    parser.add_argument("dst", type=Path)
    parser.add_argument("--scale", type=int, choices=(2, 4), default=4)
    parser.add_argument("--max-size", type=int, choices=(1024, 2048, 4096), default=4096)
    args = parser.parse_args()
    try:
        print(json.dumps(remaster(args.src, args.dst, scale=args.scale, max_size=args.max_size), sort_keys=True))
    except (OSError, TextureError) as err:
        parser.exit(1, f"{err}\n")
