"""Strict, unintegrated chroma/RGB registration experiment.

Color is used to verify correspondence, not donated by the guide. These APIs
return diagnostics/candidates only; they do not assign ImageGen provenance or
change any production counts.
"""
from __future__ import annotations

from collections import Counter
from dataclasses import dataclass

import numpy as np
from PIL import Image, ImageFilter

import bake
import retouch
import textures

CHANNELS = ("Cb", "Cr", "R", "G", "B")
TRAIN_FLOOR, HOLDOUT_FLOOR, SHIFT_PENALTY = 0.26, 0.32, 0.026
R = Image.Resampling


@dataclass
class Registration:
    x: np.ndarray
    y: np.ndarray
    strength: np.ndarray
    support: np.ndarray
    scores: list[float]
    channels: dict[str, int]
    source_eligible_tiles: int


def _planes(image):
    rgb, ycc = np.asarray(image.convert("RGB")), np.asarray(image.convert("YCbCr"))
    return dict(zip(CHANNELS, (ycc[:, :, 1], ycc[:, :, 2], rgb[:, :, 0], rgb[:, :, 1], rgb[:, :, 2])))


def _highpass(a):
    u = np.ascontiguousarray(a, dtype=np.uint8)
    low = np.asarray(Image.fromarray(u).filter(ImageFilter.GaussianBlur(1.4)), dtype=np.float32)
    return u.astype(np.float32) - low


def _source_channel(train, vis):
    """Choose one channel *only* from source fitting pixels; no fallback."""
    best, energy = None, -1.0
    for key in CHANNELS:
        values = train[key][vis].astype(np.float64)
        if len(values) < 12:
            continue
        e = float(np.var(values))
        if e >= 8**2 and e > energy:
            best, energy = key, e
    return best


def _periodic_source(signal, visible, radius):
    # A second phase matching on fitting source tiles can't prove placement.
    h, w = signal.shape
    for dy in range(-2 * radius, 2 * radius + 1):
        for dx in range(-2 * radius, 2 * radius + 1):
            if max(abs(dx), abs(dy)) < 2 or h-abs(dy) < 2 or w-abs(dx) < 2:
                continue
            y0, y1, x0, x1 = max(0,-dy), min(h,h-dy), max(0,-dx), min(w,w-dx)
            a, b = np.s_[y0:y1,x0:x1], np.s_[y0+dy:y1+dy,x0+dx:x1+dx]
            if retouch._unit_response(signal[a], signal[b], visible[a] & visible[b]) >= .97:
                return True
    return False


def _tile_axis(n):
    return np.linspace(0, n, max(1, min(4, n // 24)) + 1, dtype=int)


def _best_tile_shift(base, guide_fit, fit_mask, height_half, width_tile, rad):
    best = (-1.0, 0, 0)
    for ddy in range(-rad, rad + 1):
        for ddx in range(-rad, rad + 1):
            crop = guide_fit[rad + ddy:height_half - rad + ddy, rad + ddx:width_tile - rad + ddx]
            q = retouch._unit_response(base, crop, fit_mask) - SHIFT_PENALTY * (abs(ddx) + abs(ddy))
            if q > best[0]:
                best = (q, ddx, ddy)
    return best


def _register_tile(s, g, visible, top, bot, left, right, rad):
    mid = (top + bot) // 2
    if mid - top <= 2 * rad or bot - mid <= 2 * rad or right - left <= 2 * rad:
        return False, None
    xa, xbnd = left + rad, right - rad
    fit_mask = visible[top + rad:mid - rad, xa:xbnd]
    test_mask = visible[mid + rad:bot - rad, xa:xbnd]
    if fit_mask.sum() + test_mask.sum() < 24 or min(fit_mask.sum(), test_mask.sum()) < 12:
        return False, None
    # Cache only the source training channels; the guide and both
    # holdout images have no role in this choice.
    fit = np.s_[rad:mid - top - rad, rad:right - left - rad]
    test = np.s_[rad:bot - mid - rad, rad:right - left - rad]
    source_fit = {k: _highpass(s[k][top:mid, left:right])[fit] for k in CHANNELS}
    chosen = _source_channel(source_fit, fit_mask)
    if chosen is None:
        return False, None
    base = source_fit[chosen]
    if _periodic_source(base, fit_mask, rad):
        return True, None
    guide_fit = _highpass(g[chosen][top:mid, left:right])
    guide_test = _highpass(g[chosen][mid:bot, left:right])
    source_test = _highpass(s[chosen][mid:bot, left:right])[test]
    q, ddx, ddy = _best_tile_shift(base, guide_fit, fit_mask, mid - top, right - left, rad)
    if q < TRAIN_FLOOR:
        return True, None
    crop = guide_test[rad + ddy:bot - mid - rad + ddy, rad + ddx:right - left - rad + ddx]
    check = retouch._unit_response(source_test, crop, test_mask)
    if check < HOLDOUT_FLOOR:
        return True, None
    return True, (ddx, ddy, check, chosen)


def register(source: Image.Image, guide: Image.Image, visible: np.ndarray) -> Registration:
    """Train/test windows are disjoint even after filtering and searching.

    A horizontal gutter separates source target samples. The guide is split at
    the midpoint *before* applying the high-pass kernel to either half and the
    entire displacement search is confined to its own half. Each tile picks
    one channel on source-fit data, ranks translations on fit data, then
    evaluates only that channel and translation on the disjoint holdout.
    """
    if guide is None:
        raise ValueError("a real guide is required; source-only scans are not evidence")
    w, h = source.size
    if visible.dtype != np.bool_ or visible.shape != (h, w):
        raise ValueError("invalid UV support mask")
    if min(w, h) < 2 or guide.width < w or guide.height < h:
        raise ValueError("guide dimensions or aspect incompatible with source")
    if abs(np.log((guide.width / guide.height) / (w / h))) > .10:
        raise ValueError("guide dimensions or aspect incompatible with source")
    if source.mode == "RGBA":
        visible = visible & (np.asarray(source)[:, :, 3] >= 224)
    s, g = _planes(source), _planes(guide.resize(source.size, R.BOX))
    yb, xb = _tile_axis(h), _tile_axis(w)
    dx_map, dy_map, conf = (np.zeros((len(yb) - 1, len(xb) - 1), np.float32) for _ in range(3))
    support = np.zeros((h, w), dtype=bool)
    scores, kinds, eligible = [], Counter(), 0
    rad = min(3, max(1, min(w, h) // 18))
    for iy, (top, bot) in enumerate(zip(yb, yb[1:])):
        for ix, (left, right) in enumerate(zip(xb, xb[1:])):
            is_eligible, match = _register_tile(s, g, visible, top, bot, left, right, rad)
            eligible += int(is_eligible)
            if match is None:
                continue
            ddx, ddy, check, chosen = match
            dx_map[iy, ix], dy_map[iy, ix] = ddx, ddy
            conf[iy, ix] = min(1.0, (check - .24) * 1.7)
            support[top:bot, left:right] = visible[top:bot, left:right]
            scores.append(check)
            kinds[chosen] += 1
    return Registration(dx_map, dy_map, conf, support, scores, dict(kinds), eligible)


def _independent_guide_luma(source, guide):
    """Reject source-scale guides and arithmetic-only enlarged native samples."""
    if guide.size == source.size:
        return False
    native = guide.convert("L").resize(source.size, R.BOX)
    original = source.convert("L")
    actual = retouch._luma(guide)
    # A candidate cannot claim the residual left by a stock codec/resampler
    # applied to its own downsample. This is an additional prototype veto.
    for native_control in (original, native):
        for method in (R.NEAREST, R.BILINEAR, R.BICUBIC, R.LANCZOS):
            approx = np.asarray(native_control.resize(guide.size, method), np.float32)
            if float(np.abs(actual-approx).mean()) < 1.0:
                return False
    return True


def _zero_cell_means(delta, w, h, scale):
    flat = delta.reshape(h,scale,w,scale).transpose(0,2,1,3).reshape(h,w,scale**2).astype(np.int32)
    total = flat.sum(axis=2,keepdims=True)
    sign = np.sign(total)
    budget = np.maximum(0,flat*sign)
    before = np.cumsum(budget,axis=2)-budget
    flat -= sign*np.minimum(budget,np.maximum(0,np.abs(total)-before))
    return flat.reshape(h,w,scale,scale).transpose(0,2,1,3).reshape(h*scale,w*scale)


def merge(source, base, guide, coverage, scale):
    """Apply only guide luma detail; exact per-cell integer means and chroma."""
    fit = register(source, guide, coverage)
    if len(fit.scores) < max(2, (fit.source_eligible_tiles+1)//2):
        raise ValueError("insufficient independently held-out local alignment")
    if not _independent_guide_luma(source,guide):
        raise ValueError("no independent high-resolution guide luminance")
    w,h = source.size
    size=(w*scale,h*scale)
    if base.size != size or base.mode != source.mode or source.mode not in {"RGB","RGBA"}:
        raise ValueError("invalid source-anchored reconstruction")
    recon = retouch._warp(guide,size,fit.x,fit.y,fit.strength,scale)
    native = retouch._luma(source)
    low = np.asarray(Image.fromarray(native.astype(np.uint8)).filter(ImageFilter.GaussianBlur(.85)))
    structure = np.abs(native-low)
    for axis in (0,1):
        structure = np.maximum(structure,np.abs(native-np.roll(native,1,axis=axis))*.42)
    # Same conservative luma attenuation, gain and cap as the production
    # path, without granting any same-edge bonus on a chroma-only landmark.
    safe = np.clip((18.0-structure)/14.0,0.0,1.0)
    detail = recon-retouch._scale(retouch._scale(recon,source.size,R.BOX),size,R.BICUBIC)
    detail *= retouch._scale(np.where(fit.support,safe,0.),size)
    detail *= retouch._scale(fit.strength,size)
    detail = np.clip(detail*1.28,-24.,24.)
    delta_grid = detail.reshape(h,scale,w,scale)
    delta_grid -= delta_grid.mean(axis=(1,3),keepdims=True)
    strict = np.repeat(np.repeat(fit.support,scale,axis=0),scale,axis=1)
    rgb = np.asarray(base).copy()
    allowed = np.minimum(255.0-rgb[:,:,:3].max(axis=2),rgb[:,:,:3].min(axis=2))
    delta = np.clip(np.where(strict,detail,0),-allowed,allowed).round().astype(np.int16)
    delta = _zero_cell_means(delta,w,h,scale)
    if np.count_nonzero(delta) < max(32,delta.size//500) or np.abs(delta).sum()/delta.size < .015:
        raise ValueError("locally accepted generated contribution too small")
    rgb[:,:,:3] = rgb[:,:,:3].astype(np.int16)+delta[:,:,None]
    return Image.fromarray(rgb), {"registered_tiles":len(fit.scores),"source_eligible_tiles":fit.source_eligible_tiles,
                                 "channels":fit.channels,"worst_holdout":min(fit.scores),"production_counted":False}


def probe_codec(original, ext, guide, coverage, scale, *, additive=False, tile=False):
    """Only a real guide + existing output gates yield a prototype candidate."""
    source = textures._decode(original,ext)
    if type(scale) is not int or scale not in (2, 4, 8, 16):
        raise ValueError("probe dimensions exceed native scale contract")
    uv_size = tuple(n*scale for n in source.size)
    if max(uv_size) > 4096:
        raise ValueError("probe dimensions exceed native scale contract")
    black = retouch.black_mask(source,scale) if additive else None
    base = bake._anchored_base(source,uv_size,ext,additive)
    base,_ = retouch.matte(base,source,scale)
    art,m = merge(source,base,guide,coverage,scale)
    payload,decoded,checks = bake._finish(art,original,ext,black,tile)
    _,control,_ = bake._finish(base,original,ext,black,tile)
    diff = np.abs(decoded[:,:,:3].astype(np.int16)-control[:,:,:3].astype(np.int16)).max(axis=2)
    if np.count_nonzero(diff>=2) < max(32,diff.size//1500) or diff.mean() < .02:
        raise ValueError("generated detail not distinguishable after final codec")
    m.update(checks)
    m.update(bake._metric(source,decoded))
    if m["native_mean_rgb_error"] > (12 if tile else 5.5) or m["native_max_rgb_bias"] > (5 if tile else 2):
        raise ValueError("decoded native-resolution color anchoring drifted")
    if not tile and ext==".ozt" and m["alpha_coverage_drift"] > .65:
        raise ValueError("decoded alpha balance drifted")
    return payload,m
