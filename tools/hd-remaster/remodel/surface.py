"""Rebuild original material surfaces with authored maps and native containers.
Entry: rebuild consumes source pixels, optional guides, and geometry bake outputs.
read_source normalizes native OZJ/OZT through the same alpha assumptions as the client.
Preserve color and alpha outside the validated source and authoring footprint.
Texture dimensions are in pixels and checked against the requested power-of-two budget.
"""

from __future__ import annotations
import hashlib
from functools import lru_cache
from pathlib import Path
import struct
import sys
import numpy as np
from PIL import Image, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import textures
from profiles import role


def read_source(path: str | Path) -> Image.Image:
    path = Path(path)
    if path.suffix.lower() != ".ozt":
        return textures.decode(path)
    data = textures._read(path)
    if len(data) < 22:
        raise ValueError("truncated OZT")
    ident, cmap, kind, first, ncolors, cmapbits, ox, oy, w, h, bits, desc = struct.unpack_from(
        "<BBBHHBHHHHBB", data, 4
    )
    # Native DecodeTga ignores unused map descriptor fields when no map exists;
    # old art tools wrote 24 in the unused field and sometimes padded the v2 footer.
    # The only 24-bit case has no alpha to preserve: convert opaque BGR -> BGRA.
    if not (
        0 < w <= 4096
        and 0 < h <= 4096
        and w * h <= 4096**2
        and bits in (24, 32)
        and ident == cmap == first == ncolors == 0
        and kind in (0, 2)
        and desc in (0, 8)
        and cmapbits in (0, 24, 32)
    ):
        raise ValueError("unsupported TGA layout; do not infer alpha")
    end = 22 + w * h * (bits // 8)
    if len(data) < end:
        raise ValueError("truncated OZT pixels")
    trailer = data[end:]
    if trailer and not (len(trailer) >= 26 and trailer.rstrip(b"\0").endswith(b"TRUEVISION-XFILE.")):
        raise ValueError("unrecognized TGA trailer")
    if bits == 24:
        return Image.frombytes("RGB", (w, h), data[22:end], "raw", "BGR", 0, -1).convert("RGBA")
    return Image.frombytes("RGBA", (w, h), data[22:end], "raw", "BGRA", 0, -1)


def target(src: Image.Image, size: int) -> tuple[int, int]:
    largest = max(src.size)
    factor = 1
    while (1 << ((largest * factor * 2) - 1).bit_length()) <= size:
        factor *= 2
    return src.width * factor, src.height * factor


def _luma(rgb):
    return rgb[:, :, 0] * 0.22 + rgb[:, :, 1] * 0.68 + rgb[:, :, 2] * 0.10


def _field(maps):
    total = np.zeros((128, 128, 3), np.float32)
    for texmap in maps:
        a = np.asarray(Image.open(texmap).convert("RGB"), np.float32) / 255
        total[:, :, :2] += a[:, :, :2] * a[:, :, 2, None]
        total[:, :, 2] += a[:, :, 2]
    div = np.maximum(total[:, :, 2], 1)
    ao = np.where(total[:, :, 2] > 0, total[:, :, 0] / div, 1)
    curvature = total[:, :, 1] / div
    return Image.fromarray(np.uint8((ao - 1) * 20 + curvature * 8 + 128)).filter(ImageFilter.GaussianBlur(1.1))


def rebuild(
    src: Path,
    dst: Path,
    rel: str,
    used_by: list[str],
    maps: list[Path],
    reference: Path | None = None,
    size: int = 1024,
) -> dict[str, object]:
    src = Path(src)
    dst = Path(dst)
    original = read_source(src)
    size = target(original, size)
    alpha = original.mode == "RGBA"
    # Pillow's RGBa is linear in alpha (not in gamma), preventing matte color fringe.
    rgb = (
        original.convert("RGBa").resize(size, Image.Resampling.LANCZOS).convert("RGBA")
        if alpha
        else original.resize(size, Image.Resampling.LANCZOS)
    )
    pix = np.asarray(rgb.convert("RGB")).astype(np.float32)
    original_hi = pix.copy()
    w = pix.shape[1]
    detail = np.asarray(
        rgb.convert("L").filter(
            ImageFilter.UnsharpMask(radius=max(1, w / original.width * 0.55), percent=68, threshold=3)
        ),
        np.float32,
    ) - np.asarray(rgb.convert("L"), np.float32)
    pix += detail[:, :, None] * 0.6
    if reference:
        pix = _register_reference(pix, rgb, reference, size)
    lum = _luma(original_hi)
    strength = np.clip(lum / 25, 0, 1) * np.clip((255 - lum) / 35, 0, 1)
    _apply_material_grain(pix, strength, original, rel, used_by)
    if maps:
        field = np.asarray(_field(maps).resize(size, Image.Resampling.BILINEAR), np.float32) - 128
        pix += (field * strength * 0.58)[:, :, None]
    pix = np.uint8(np.clip(np.rint(pix), 0, 255))
    if not alpha:
        # JPEG is an 8x8 transform. Zero entire MCU-aligned interior tiles,
        # so isolated protected black blocks survive a decode exactly.
        black = np.asarray(original.convert("RGB")).max(2) <= 1
        mask = np.asarray(Image.fromarray(black).resize(size, Image.Resampling.NEAREST))
        pix[mask] = 0
        image = Image.fromarray(pix)
    else:
        al = np.asarray(rgb)[:, :, 3].copy()
        arr = np.dstack((pix, al))
        textures._bleed(arr, 2)
        image = Image.fromarray(arr)
    extension = src.suffix.lower()
    raw = textures._encode(image, src.read_bytes(), extension)
    peak = _verify_encoded_surface(raw, extension, size, alpha, al if alpha else mask)
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_bytes(raw)
    return {
        "path": rel,
        "source_size": list(original.size),
        "result_size": list(size),
        "geometry_bakes": len(maps),
        "registered_art_reference": bool(reference),
        "alpha": alpha,
        "black_tile_peak": peak,
        "sha256": hashlib.sha256(raw).hexdigest(),
    }


def _register_reference(
    pix: np.ndarray,
    rgb: Image.Image,
    reference: Path,
    size: tuple[int, int],
) -> np.ndarray:
    w = pix.shape[1]
    ref = Image.open(reference).convert("RGB").resize(size, Image.Resampling.LANCZOS)
    re = np.asarray(ref, np.float32)
    ref_low = np.asarray(ref.filter(ImageFilter.GaussianBlur(max(2, w / 62))), np.float32)
    src_low = np.asarray(rgb.convert("RGB").filter(ImageFilter.GaussianBlur(max(2, w / 62))), np.float32)
    # Locally match luminance/palette to the source. Reduce influence drastically
    # at mismatched islands, never move a UV seam to fit a guessed feature.
    mismatch = np.abs(src_low - ref_low).mean(2)
    weight = np.clip(1 - (mismatch - 24) / 55, 0.08, 0.9)[:, :, None]
    return (1 - weight) * pix + weight * (re + np.clip(src_low - ref_low, -50, 50) * 0.77)


def _apply_material_grain(
    pix: np.ndarray,
    strength: np.ndarray,
    original: Image.Image,
    rel: str,
    used_by: list[str],
) -> None:
    h, w = pix.shape[:2]
    rng = np.random.default_rng(int.from_bytes(hashlib.sha256(rel.casefold().encode()).digest()[:8], "little"))
    noise = rng.standard_normal((h, w), dtype=np.float32)
    x = np.arange(w, dtype=np.float32)[None, :]
    y = np.arange(h, dtype=np.float32)[:, None]
    category = role(used_by[0] if used_by else rel, Path(rel).stem, "")
    name = Path(rel).stem.lower()
    if category in ("plate", "edge"):
        grain = np.sin(y * 2.63 + x * 0.10 + 1.1 * np.sin(x * 0.035)) * 0.68 + noise * 0.36
    elif category == "hair":
        grain = 0.95 * np.sin(x * 1.35 + 0.36 * y + 3.1 * np.sin(y * 0.024)) + 0.38 * noise
    elif category in ("cloth", "leather") or "robe" in name:
        grain = (
            (np.sin(x * 2.4) * np.cos(y * 1.3) * 0.95 + np.sin(y * 2.44) * 0.90 + noise * 0.36)
            if category != "leather"
            else (noise * 0.85 + np.sin(y * 0.83 + x * 1.11) * 0.60)
        )
    else:
        grain = noise * 0.69 + np.sin(x * 1.74) * np.cos(y * 1.16) * 0.48
    # Leave genuinely uniform 2x2 swatches and colored index maps uniform.
    if np.ptp(np.asarray(original.convert("L"))) > 12:
        pix += (grain * strength)[:, :, None] * 1.75


def _verify_encoded_surface(
    raw: bytes,
    extension: str,
    size: tuple[int, int],
    alpha: bool,
    protected: np.ndarray,
) -> int | None:
    w, h = size
    peak = None
    reread = textures._decode(raw, extension, canonical=True)
    if reread.size != size or (reread.mode == "RGBA") != alpha:
        raise ValueError("invalid material output")
    if alpha:
        if not np.array_equal(np.asarray(reread)[:, :, 3], protected):
            raise ValueError("OZT alpha changed in encoding")
    elif w % 8 == 0 and h % 8 == 0 and protected.any():
        black_tiles = protected.reshape(h // 8, 8, w // 8, 8).all(axis=(1, 3))
        if black_tiles.any():
            p = np.asarray(reread).max(2).reshape(h // 8, 8, w // 8, 8).max(axis=(1, 3))
            peak = int(p[black_tiles].max())
            if peak != 0:
                raise ValueError("black interior leaked from JPEG encode")
    return peak
