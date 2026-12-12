"""Modify generated detail without moving authored UV islands or native texels.
Entry: merge registers a generated guide; encode certifies the packed output.
bake.py supplies the source pixels and UV mask from the original BMD.
Use straight-alpha only for storage and preserve premultiplied edge math.
Verify the additive black matte in Pillow and both original/HD client JPEG modes.
"""

from __future__ import annotations

import ctypes
from ctypes.util import find_library
from functools import lru_cache
import io
import os

import numpy as np
from PIL import Image, ImageFilter

import textures

R = Image.Resampling


def _luma(im):
    return np.asarray(im.convert("L"), np.float32)


def _gray(v):
    return Image.fromarray(np.ascontiguousarray(v, dtype=np.float32))


def _scale(v, size, algo=R.BILINEAR):
    return np.asarray(_gray(v).resize(size, algo))


def _unit_response(a, b, valid):
    x, y = a[valid].astype(np.float64), b[valid].astype(np.float64)
    if len(x) < 12:
        return -1.0
    x -= x.mean()
    y -= y.mean()
    xx, yy = (x * x).sum(), (y * y).sum()
    if min(xx, yy) < len(x) * 8**2:
        return -1.0
    return float((x * y).sum() / np.sqrt(xx * yy))


def register(
    source: Image.Image, guide: Image.Image, evidence: np.ndarray
) -> tuple[np.ndarray, np.ndarray, np.ndarray, list[float]]:
    """Find bounded local X/Y translations; never move source geometry.

    Fit against already-present luminance structure, with margins and a holdout
    gate. A source-only silhouette is not evidence of a generated detail.
    """
    w, h = source.size
    native = _luma(source)
    proposed = _luma(guide.resize(source.size, R.BOX))
    a = native - np.asarray(Image.fromarray(native.astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.4)))
    b = proposed - np.asarray(Image.fromarray(proposed.astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.4)))
    width_tile = min(w, max(12, w // 4))
    height_tile = min(h, max(12, h // 4))
    # Non-overlapping fitting tiles; soft fields make the acceptance and
    # translation mix continuous at tile boundaries.
    cols, rows = max(1, w // width_tile), max(1, h // height_tile)
    xbound, ybound = np.linspace(0, w, cols + 1, dtype=int), np.linspace(0, h, rows + 1, dtype=int)
    shift_x, shift_y = (np.zeros((rows, cols), np.float32) for _ in range(2))
    quality = np.zeros((rows, cols), np.float32)
    scores = []
    r = min(3, max(1, min(w, h) // 18))
    bp = np.pad(b, r, mode="edge")
    for i in range(rows):
        top, bot = ybound[i : i + 2]
        for j in range(cols):
            left, right = xbound[j : j + 2]
            vis = evidence[top:bot, left:right]
            if vis.sum() < 24:
                continue
            fit = _best_tile_registration(a, bp, vis, (top, bot, left, right), r)
            if fit is None:
                continue
            dx, dy, check = fit
            quality[i, j] = min(1.0, (check - 0.24) * 1.7)
            shift_x[i, j], shift_y[i, j] = dx, dy
            scores.append(check)
    return shift_x, shift_y, quality, scores


def _best_tile_registration(
    native: np.ndarray,
    padded: np.ndarray,
    vis: np.ndarray,
    tile: tuple[int, int, int, int],
    radius: int,
) -> tuple[float, float, float] | None:
    top, bot, left, right = tile
    r = radius
    yidx, xidx = np.indices(vis.shape)
    holdout = (xidx + 2 * yidx) % 3 == 0
    base = native[top:bot, left:right]
    best = (-1.0, 0.0, 0.0)
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            crop = padded[top + r + dy : bot + r + dy, left + r + dx : right + r + dx]
            corr = _unit_response(base, crop, vis & ~holdout)
            priority = corr - 0.026 * (abs(dx) + abs(dy))
            if priority > best[0]:
                best = (priority, dx, dy)
    if best[0] < 0.26:
        return None
    _, dx, dy = best
    crop = padded[top + r + dy : bot + r + dy, left + r + dx : right + r + dx]
    check = _unit_response(base, crop, vis & holdout)
    if check < 0.32:
        return None
    return dx, dy, check


def _warp(guide, size, sx, sy, confidence, scale):
    hi = _luma(guide.resize(size, R.LANCZOS))
    w, h = size
    # Sample neighboring texels manually; scipy/OpenCV are not necessary.
    sx = _scale(sx * confidence, size) * scale
    sy = _scale(sy * confidence, size) * scale
    x = np.clip(np.arange(w, dtype=np.float32)[None, :] + sx, 0, w - 1)
    y = np.clip(np.arange(h, dtype=np.float32)[:, None] + sy, 0, h - 1)
    xi, yi = x.astype(np.intp), y.astype(np.intp)
    dx, dy = x - xi, y - yi
    xp, yp = np.minimum(xi + 1, w - 1), np.minimum(yi + 1, h - 1)
    return (
        (1 - dy) * ((1 - dx) * hi[yi, xi] + dx * hi[yi, xp]) + dy * ((1 - dx) * hi[yp, xi] + dx * hi[yp, xp])
    ).astype(np.float32)


def merge(
    source: Image.Image, base: Image.Image, guide: Image.Image, coverage: np.ndarray, scale: int
) -> tuple[Image.Image, dict[str, int | float]]:
    """Retain source chroma, native texel averages, UV boundaries, and alpha.

    Apply only bounded *generated* high-frequency luminance. A paired
    counterfactual (same bake without the guide) decides whether it counts.
    """
    sw, sh = source.size
    if guide.width < sw or guide.height < sh:
        raise textures.TextureError("generated reference is smaller than source")
    # The generator often returns a square canvas for a rectangular source.
    # Do not guess its crop, padding or aspect: edits must preserve geometry.
    if abs(np.log((guide.width / guide.height) / (sw / sh))) > 0.10:
        raise textures.TextureError("generated reference aspect differs from original; refusing to guess crop")
    visible = coverage.copy()
    if source.mode == "RGBA":
        visible &= np.asarray(source)[:, :, 3] >= 224
    if visible.sum() < 24:
        raise textures.TextureError("insufficient verified UV-island interior")
    sx, sy, confidence, scores = register(source, guide, visible)
    if not scores:
        raise textures.TextureError("no locally registerable UV structure")
    target = base.size
    recon = _warp(guide, target, sx, sy, confidence, scale)
    # Remove low-frequency luminance and all generated chroma. Detect landmark
    # neighborhood edges on the *native* map, then attenuate nearby residuals.
    source_luma = _luma(source)
    low = np.asarray(Image.fromarray(source_luma.astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.85)))
    structure = np.abs(source_luma - low)
    for a in (0, 1):
        structure = np.maximum(structure, np.abs(source_luma - np.roll(source_luma, 1, axis=a)) * 0.42)
    detail = recon - _scale(_scale(recon, source.size, R.BOX), target, R.BICUBIC)
    # Matching a strong original edge can improve lip strokes, engraving,
    # bonds and bevels at the existing location. Do not suppress them all
    # merely because the source gradient is strong; keep the lowest strength
    # where that edge or its semantic neighborhood could move.
    aligned = _scale(recon, source.size, R.BOX)
    gy0, gx0 = np.gradient(source_luma)
    gy1, gx1 = np.gradient(aligned)
    dot = (gx0 * gx1 + gy0 * gy1) / np.maximum(1.0, np.hypot(gx0, gy0) * np.hypot(gx1, gy1))
    safe = np.clip((18.0 - structure) / 14.0, 0.0, 1.0)
    same_edge = np.maximum(0.0, (dot - 0.70) / 0.30) * np.clip(np.hypot(gx0, gy0) / 24.0, 0.0, 1.0)
    safe = np.maximum(safe, 0.45 * same_edge)
    detail *= _scale(np.where(visible, safe, 0.0), target)
    detail *= _scale(confidence, target)
    detail = np.clip(detail * 1.28, -24.0, 24.0)
    # Recenter every native texel's high-frequency residual. This is stronger
    # than an image-wide histogram match: landmark input samples do not move.
    grid = detail.reshape(sh, scale, sw, scale)
    grid -= grid.mean(axis=(1, 3), keepdims=True)
    strict = np.repeat(np.repeat(visible, scale, axis=0), scale, axis=1)
    detail = np.where(strict, detail, 0.0)
    rgba = np.asarray(base).copy()
    allowed = np.minimum(255.0 - rgba[:, :, :3].max(axis=2), rgba[:, :, :3].min(axis=2))
    detail = np.clip(detail, -allowed, allowed).round().astype(np.int16)
    rgba[:, :, :3] = rgba[:, :, :3].astype(np.int16) + detail[:, :, None]
    if np.count_nonzero(detail) < max(32, detail.size // 500) or np.abs(detail).sum() / detail.size < 0.015:
        raise textures.TextureError("locally accepted generated contribution too small")
    metrics = {
        "registered_tiles": len(scores),
        "best_holdout_corr": round(max(scores), 4),
        "lowest_accepted_holdout_corr": round(min(scores), 4),
        "max_registration_offset_native": int(max(abs(sx).max(), abs(sy).max())),
        "uv_interior_fraction": round(float(visible.mean()), 6),
        "generated_input_width": guide.width,
        "generated_input_height": guide.height,
    }
    return Image.fromarray(rgba), metrics


def matte(image: Image.Image, source: Image.Image, scale: int) -> tuple[Image.Image, int]:
    """Straight-alpha storage from premul source resampling with edge repair.

    Infer a white-matte component only at mixed-alpha pixels near matching
    opaque color. Do not reinterpret dark or fully opaque pixels.
    """
    if image.mode != "RGBA":
        return image, 0
    rgba = np.asarray(image).copy()
    alpha = rgba[:, :, 3]
    if alpha.min() == 255:
        return image, 0
    edge = (alpha > 0) & (alpha < 224)
    solid = alpha >= 248
    if not edge.any() or not solid.any():
        return image, 0
    front = rgba.copy()
    front[:, :, 3] = np.where(solid, 255, 0)
    textures._bleed(front, min(4, scale))
    # _bleed does not change alpha. Compute valid propagation reach separately.
    reach = (
        np.asarray(
            Image.fromarray(solid.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(2 * min(4, scale) + 1))
        )
        > 0
    )
    rgb, anchor = rgba[:, :, :3].astype(np.int16), front[:, :, :3].astype(np.int16)
    observed = rgb - anchor
    available = 255 - anchor
    mask = edge & reach & (available.min(axis=2) > 38) & (observed.min(axis=2) > 7)
    ratio = np.divide(observed, np.maximum(available, 1))
    mask &= (ratio.max(axis=2) - ratio.min(axis=2)) < 0.17
    if mask.any():
        rgba[:, :, :3][mask] = (rgb[mask] - np.minimum(10, (observed[mask] + 1) // 3)).astype(np.uint8)
        textures._bleed(rgba, min(4, scale))
    return Image.fromarray(rgba), int(mask.sum())


def _join_axis(a, axis, jpeg):
    b = np.swapaxes(a, 0, axis)
    n = len(b)
    if n < 16:
        raise textures.TextureError("tile too small to blend opposite edges without flattening")
    exact = 8 if jpeg else 2  # Match entire outer JPEG blocks on both ends.
    taper = min(n // 2, exact * 3 if jpeg else max(4, min(24, n // 12)))
    if taper <= exact:
        raise textures.TextureError("tile has no interior after seam feathering")
    edge = (b[0] + b[-1]) / 2
    for i in range(taper):
        t = min(1.0, max(0.0, (i - exact + 1) / (taper - exact)))
        k = t * t * (3.0 - 2.0 * t)
        b[i] = edge * (1.0 - k) + b[i] * k
        b[-1 - i] = edge * (1.0 - k) + b[-1 - i] * k


def periodic(image: Image.Image) -> Image.Image:
    if any(n & (n - 1) for n in image.size):
        raise textures.TextureError("GL_REPEAT requires POT atlas; preserving legacy padding")
    a = np.array(image, np.float32)
    has_alpha = image.mode == "RGBA"
    if has_alpha:
        a[:, :, :3] *= a[:, :, 3:4] / 255.0
    _join_axis(a, 0, not has_alpha)
    _join_axis(a, 1, not has_alpha)
    if has_alpha:
        np.divide(a[:, :, :3] * 255.0, a[:, :, 3:4], out=a[:, :, :3], where=a[:, :, 3:4] > 0.0)
    return Image.fromarray(a.round().clip(0, 255).astype(np.uint8))


def seam_error(pixels: np.ndarray | Image.Image) -> tuple[int, int]:
    a = np.array(pixels, dtype=np.int16)
    c0, c1 = 0, 0
    for axis in (0, 1):
        b = np.swapaxes(a, 0, axis)
        c0 = max(c0, int(np.abs(b[0] - b[-1]).max()))
        c1 = max(c1, int(np.abs((b[1] - b[0]) - (b[-1] - b[-2])).max()))
    return c0, c1


@lru_cache
def _turbo():
    lib = os.environ.get("MU_HD_TURBOJPEG") or find_library("turbojpeg")
    if not lib:
        raise textures.TextureError("libturbojpeg required for native decode certification")
    dll = ctypes.CDLL(lib)
    dll.tjInitDecompress.argtypes = []
    dll.tjInitDecompress.restype = ctypes.c_void_p
    dll.tjDestroy.argtypes = [ctypes.c_void_p]
    dll.tjDestroy.restype = ctypes.c_int
    dll.tjDecompress2.argtypes = [
        ctypes.c_void_p,
        ctypes.c_void_p,
        ctypes.c_ulong,
        ctypes.c_void_p,
        *([ctypes.c_int] * 5),
    ]
    dll.tjDecompress2.restype = ctypes.c_int
    return dll


def native_read_jpeg(payload: bytes, size: tuple[int, int], *, hd: bool = False) -> np.ndarray:
    w, h = size
    dll = _turbo()
    hnd = dll.tjInitDecompress()
    if not hnd:
        raise textures.TextureError("could not initialize turbojpeg")
    out = np.empty((h, w, 3), np.uint8)
    jpeg = payload[24:]
    try:
        # GlobalBitmap selects accurate DCT for a loaded HD overlay and fast
        # DCT for the original/legacy route. Enforce the same contracts in both.
        flags = 4096 if hd else 2048
        if dll.tjDecompress2(hnd, jpeg, len(jpeg), out.ctypes.data, w, 0, h, 0, flags):
            mode = "ACCURATEDCT" if hd else "FASTDCT"
            raise textures.TextureError(f"client {mode} could not decode emitted JPEG")
        return out
    finally:
        dll.tjDestroy(hnd)


def _jpeg(image, original, *, keep_zero=False):
    stream = io.BytesIO()
    if keep_zero:
        # Encoder and decoder use independent RGB DCT channels, avoiding
        # chroma bleed into exact black. Still verify both round trips below.
        image.save(stream, "JPEG", quality=100, keep_rgb=True)
    else:
        image.save(stream, "JPEG", quality=97, subsampling=0)
    return original[:24] + stream.getvalue()


def black_mask(source: Image.Image, scale: int) -> np.ndarray:
    peaks = np.asarray(source.convert("RGB")).max(axis=2)
    # Entire nearest-neighbor areas belonging to a dark native texel, not a
    # redefined/shrunken padding core. The policy classifies a known additive
    # texture; opaque dark albedos never use this by default.
    near = peaks <= 3
    return np.repeat(np.repeat(near, scale, axis=0), scale, axis=1)


def encode(
    image: Image.Image, original: bytes, ext: str, *, black: np.ndarray | None = None, tile: bool = False
) -> tuple[bytes, np.ndarray, dict]:
    if black is not None:
        payload, pillow, native, metrics = _encode_additive_jpeg(image, original, ext, black)
    else:
        payload = _jpeg(image, original) if ext == ".ozj" else textures._encode(image, original, ext)
        pillow = np.asarray(textures._decode(payload, ext, canonical=True))
        native = native_read_jpeg(payload, image.size) if tile and ext == ".ozj" else pillow
        metrics = {}
    if tile:
        e0, e1 = np.maximum(seam_error(native), seam_error(pillow)).tolist()
        if ext == ".ozj":
            accurate = native_read_jpeg(payload, image.size, hd=True)
            e0, e1 = np.maximum((e0, e1), seam_error(accurate)).tolist()
        if e0 > 0 or e1 > 0:
            raise textures.TextureError(f"postdecode periodicity failed C0={e0}, C1={e1}")
        metrics.update(tile_c0=e0, tile_c1=e1)
    return payload, pillow, metrics


def _encode_additive_jpeg(
    image: Image.Image,
    original: bytes,
    ext: str,
    black: np.ndarray,
) -> tuple[bytes, np.ndarray, np.ndarray, dict]:
    if ext != ".ozj" or not black.any():
        raise textures.TextureError("additive gate has no source-defined black background")
    arr = np.asarray(image.convert("RGB")).copy()
    arr[black] = 0
    arr0 = arr.copy()
    peak = -1
    # JPEG 8x8 blocks are independent for RGB at 1:1 sampling. If
    # quantizing a mixed block pollutes black pixels, suppress only
    # failing blocks until RGB is exactly black in both decoders.
    for index in range(5):
        payload = _jpeg(Image.fromarray(arr), original, keep_zero=True)
        pillow = np.asarray(textures._decode(payload, ext))
        native = native_read_jpeg(payload, image.size)
        accurate = native_read_jpeg(payload, image.size, hd=True)
        peak = max(int(a[black].max()) for a in (pillow, native, accurate))
        if peak == 0:
            break
        if index == 4:
            raise textures.TextureError(f"JPEG black peak {peak}; refusing output")
        failed = black & (np.maximum(np.maximum(pillow, native), accurate).max(axis=2) > 0)
        for r, c in np.unique(np.column_stack(np.where(failed)) // 8, axis=0):
            y, x = r * 8, c * 8
            if index >= 2:
                arr[y : y + 8, x : x + 8] = 0
            else:
                arr[y : y + 8, x : x + 8] = arr0[y : y + 8, x : x + 8] // (2 + 2 * index)
    visible_mass = arr0.sum(dtype=np.float64)
    loss = (visible_mass - arr.sum(dtype=np.float64)) / max(1.0, visible_mass)
    if loss > 0.035:
        raise textures.TextureError(f"black-safe JPEG loses {100*loss:.2f}% additive light")
    metrics = {
        "additive_black_peak": peak,
        "additive_black_pixels": int(black.sum()),
        "additive_light_loss": round(loss, 6),
        "additive_decode": "Pillow+MuMain/libturbojpeg FASTDCT & ACCURATEDCT",
    }
    return payload, pillow, native, metrics
