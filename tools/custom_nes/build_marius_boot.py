#!/usr/bin/env python3
"""Patch the boot (start) artwork of a custom image from a supplied PNG.

The VT18 background exposes four 16-colour attribute palettes (one per
16x16 block).  The image is contained (not cropped) inside 256x240, mapped to
VT-encodable colours, then quantised to four palettes: the letterbox cluster
owns the first palette (whose first three low bytes are shared with the
scanline table at $06E000), and the remaining three palettes cover the art.
"""
from __future__ import annotations

from collections import deque
from pathlib import Path

import numpy as np
from PIL import Image, ImageOps

from art_utils import build_banded_atlases, encode_vt, _rle

BANDS = ((0, 6), (6, 12), (12, 18), (18, 24), (24, 30))
BOUNDARY_IDS = {6: 0, 12: 32, 18: 64, 24: 96}
# Palette 0 slots 0..2 have their low bytes pinned by the scanline table at
# $06E000-$06E004 ($2F,$30,$30,$30,$00).  These (low, high) pairs decode to
# black and two useful greys while keeping those pinned lows.
FORCED = (
    (0x30, 0x00, (0, 0, 0)),
    (0x30, 0x3F, (66, 66, 66)),
    (0x00, 0x0A, (132, 132, 132)),
)


def _block_stats(vt: np.ndarray, cand: np.ndarray):
    H, W = 240, 256
    cidx = np.zeros((H, W), np.int32)
    for i, colour in enumerate(cand):
        cidx[(vt == colour).all(axis=2)] = i
    by = np.arange(H) // 16
    bx = np.arange(W) // 16
    bid = by[:, None] * 16 + bx[None, :]
    counts = np.zeros((240, len(cand)), np.int32)
    for block in range(240):
        counts[block] = np.bincount(cidx[bid == block], minlength=len(cand))
    return cidx, bid, counts


def _kmeans_blocks(H: np.ndarray, seeds: list[int]) -> np.ndarray:
    """Deterministic k-means on per-block colour histograms."""
    cent = np.array([H[np.argmax(H[:, seed])] for seed in seeds])
    labels = np.zeros(len(H), np.int32)
    for _ in range(40):
        dist = ((H[:, None, :] - cent[None, :, :]) ** 2).sum(axis=2)
        labels = dist.argmin(axis=1)
        new = []
        for group in range(len(cent)):
            members = labels == group
            if not members.any():
                far = int(np.argmax(dist.min(axis=1)))
                labels[far] = group
                new.append(H[far])
            else:
                new.append(H[members].mean(axis=0))
        new = np.array(new)
        if np.allclose(new, cent):
            break
        cent = new
    return labels


PALETTE_SMOOTHNESS = 8000.0


def _smooth_assign(errs: np.ndarray, assign: np.ndarray,
                   lam: float) -> np.ndarray:
    """ICM smoothing of the per-16x16 block palette labels.

    The four palettes have many near-duplicate greens; without a spatial
    prior a smooth sky flips between palettes every 16 pixels and shows
    square palette seams.  A Potts penalty makes adjacent blocks keep the
    same palette unless the colour error clearly outweighs the switch.
    """
    grid = assign.reshape(15, 16).copy()
    for _ in range(40):
        changed = 0
        for by in range(15):
            for bx in range(16):
                degree = 0
                neighbours = np.zeros(4)
                for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    ny, nx = by + dy, bx + dx
                    if 0 <= ny < 15 and 0 <= nx < 16:
                        degree += 1
                        neighbours[grid[ny, nx]] += 1
                cost = errs[by * 16 + bx] + lam * (degree - neighbours)
                best = int(cost.argmin())
                if best != grid[by, bx]:
                    grid[by, bx] = best
                    changed += 1
        if not changed:
            break
    return grid.reshape(-1).astype(np.int32)


def _greedy_palette(counts, dist, usable, blocks, initial):
    weight = counts[blocks].sum(axis=0).astype(np.float64)
    chosen = list(initial)
    err = np.full(dist.shape[0], np.inf)
    for colour in chosen:
        err = np.minimum(err, dist[:, colour])
    for _ in range(16 - len(chosen)):
        gain = np.full(dist.shape[0], -1e18)
        for colour in usable:
            if colour in chosen:
                continue
            gain[colour] = (weight * (err - np.minimum(err, dist[:, colour]))).sum()
        colour = int(np.argmax(gain))
        if gain[colour] <= 0:
            break
        chosen.append(colour)
        err = np.minimum(err, dist[:, colour])
    return chosen


def _render_assignment(assign, palettes, cand, vt, bid):
    idx_map = np.zeros((240, 256), np.uint8)
    shown = np.zeros((240, 256, 3), np.int32)
    for block in range(240):
        palette = palettes[assign[block]]
        ids = np.array(palette)
        mask = bid == block
        pixels = vt[mask]
        dd = ((pixels[:, None, :] - cand[None, ids, :]) ** 2).sum(axis=2)
        slot = dd.argmin(axis=1)
        idx_map[mask] = slot
        shown[mask] = cand[ids[slot]]
    return idx_map, shown


def _unify_background(assign, palettes, counts, dist, usable, forced_idx,
                      cand, vt, bid, raw, max_delta=0.05):
    """Merge the sky above/through the largest background region.

    The block optimiser can leave a bright cloud or the dark upper corners in
    small palettes, producing 16-pixel squares in an otherwise smooth sky.
    Find the largest connected palette region (the background), and if it
    sits below the top edge, try extending it through every block row down to
    its bottom.  Re-select the background palette over the merged blocks and
    keep the merge only when the displayed MAE barely changes.
    """
    seen = set()
    components = []
    for block in range(240):
        if block in seen:
            continue
        palette = int(assign[block])
        queue = deque([block])
        seen.add(block)
        component = []
        while queue:
            current = queue.popleft()
            component.append(current)
            by, bx = divmod(current, 16)
            for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                ny, nx = by + dy, bx + dx
                if not (0 <= ny < 15 and 0 <= nx < 16):
                    continue
                neighbour = ny * 16 + nx
                if neighbour not in seen and int(assign[neighbour]) == palette:
                    seen.add(neighbour)
                    queue.append(neighbour)
        components.append((palette, component))
    palette, component = max(components, key=lambda item: len(item[1]))
    if len(component) < 60:
        return assign, palettes
    top = min(block // 16 for block in component)
    bottom = max(block // 16 for block in component)
    if top == 0 or bottom < 9:
        return assign, palettes

    trial = assign.copy()
    rows = np.arange(15) <= bottom
    trial[np.repeat(rows, 16)] = palette
    blocks = trial == palette
    initial = forced_idx if palette == 0 else [forced_idx[0]]
    trial_palettes = list(palettes)
    trial_palettes[palette] = _greedy_palette(
        counts, dist, usable, blocks, initial)

    _, baseline = _render_assignment(assign, palettes, cand, vt, bid)
    _, merged = _render_assignment(trial, trial_palettes, cand, vt, bid)
    base_mae = np.abs(baseline - raw).mean()
    merged_mae = np.abs(merged - raw).mean()
    if merged_mae <= base_mae + max_delta:
        print(f"boot sky: unified rows 0-{bottom} into palette {palette}, "
              f"MAE {base_mae:.3f} -> {merged_mae:.3f}")
        return trial, trial_palettes
    return assign, palettes


def _posterize_vt(canvas: Image.Image, n_colors: int) -> Image.Image:
    """Reduce the contained image to n VT-exact colours before quantising.

    Posterising in VT space avoids the noisy nearest-colour speckle that a
    smooth gradient produces when it is later forced through four small
    palettes.
    """
    raw = np.asarray(canvas, dtype=np.int32)
    flat = raw.reshape(-1, 3)
    uniq, inv = np.unique(flat, axis=0, return_inverse=True)
    vt_of_uniq = np.array(
        [encode_vt(tuple(int(v) for v in colour))[2] for colour in uniq],
        dtype=np.int32)
    vt = vt_of_uniq[inv].reshape(240, 256, 3)
    cand, counts = np.unique(vt.reshape(-1, 3), axis=0, return_counts=True)
    dist = ((cand[:, None, :] - cand[None, :, :]) ** 2).sum(axis=2).astype(
        np.float64)
    weight = counts.astype(np.float64)
    chosen = [int(np.argmax(weight))]
    err = dist[chosen[0]].copy()
    while len(chosen) < n_colors:
        gain = np.array([
            (weight * (err - np.minimum(err, dist[:, colour]))).sum()
            for colour in range(len(cand))])
        gain[chosen] = -1
        colour = int(np.argmax(gain))
        if gain[colour] <= 0:
            break
        chosen.append(colour)
        err = np.minimum(err, dist[:, colour])
    ids = np.array(chosen)
    pixels = vt.reshape(-1, 3).astype(np.int32)
    dd = ((pixels[:, None, :] - cand[None, ids, :]) ** 2).sum(axis=2)
    posterized = cand[ids[dd.argmin(axis=1)]].reshape(240, 256, 3)
    print(f"posterized to {len(chosen)} VT colours")
    return Image.fromarray(posterized.astype(np.uint8))


def _quantise(canvas: Image.Image):
    raw = np.asarray(canvas, dtype=np.int32)
    flat = raw.reshape(-1, 3)
    uniq, inv = np.unique(flat, axis=0, return_inverse=True)
    vt_of_uniq = np.array(
        [encode_vt(tuple(int(v) for v in colour))[2] for colour in uniq],
        dtype=np.int32)
    vt = vt_of_uniq[inv].reshape(240, 256, 3)
    cand, counts_global = np.unique(vt.reshape(-1, 3), axis=0,
                                    return_counts=True)

    forced_idx = []
    for low, high, colour in FORCED:
        hits = np.where((cand == colour).all(axis=1))[0]
        if len(hits):
            forced_idx.append(int(hits[0]))
        else:
            cand = np.vstack([cand, np.array(colour, dtype=np.int32)])
            counts_global = np.append(counts_global, 0)
            forced_idx.append(len(cand) - 1)

    cidx, bid, counts = _block_stats(vt, cand)
    dist = ((cand[:, None, :] - cand[None, :, :]) ** 2).sum(axis=2).astype(
        np.float64)
    usable = [i for i in range(len(cand)) if i not in forced_idx]

    H = counts / np.maximum(counts.sum(axis=1, keepdims=True), 1)
    seeds = []
    for colour in ((0, 0, 0), (191, 193, 129), (124, 147, 76), (41, 62, 32)):
        hits = np.where((cand == colour).all(axis=1))[0]
        seeds.append(int(hits[0]) if len(hits) else 0)
    labels = _kmeans_blocks(H, seeds)

    # The cluster that owns the letterbox/dark blocks becomes palette 0 so
    # the pinned scanline-table lows match the block's colours.
    black_frac = np.array(
        [H[labels == group, forced_idx[0]].sum() for group in range(4)])
    palette_zero = int(np.argmax(black_frac))
    order = [palette_zero] + [g for g in range(4) if g != palette_zero]

    palettes = []
    assign = np.zeros(240, np.int32)
    for slot, group in enumerate(order):
        blocks = labels == group
        initial = forced_idx if slot == 0 else [forced_idx[0]]
        palettes.append(_greedy_palette(counts, dist, usable, blocks, initial))
        assign[blocks] = slot

    def palette_err(palette):
        ids = np.array(palette, dtype=int)
        return counts @ dist[:, ids].min(axis=1)

    for _ in range(10):
        errs = np.stack([palette_err(p) for p in palettes], axis=1)
        new_assign = _smooth_assign(errs, assign, PALETTE_SMOOTHNESS)
        new_palettes = []
        for index in range(4):
            blocks = new_assign == index
            if not blocks.any():
                new_palettes.append(palettes[index])
                continue
            initial = forced_idx if index == 0 else [forced_idx[0]]
            new_palettes.append(
                _greedy_palette(counts, dist, usable, blocks, initial))
        if new_palettes == palettes and (new_assign == assign).all():
            break
        palettes, assign = new_palettes, new_assign

    errs = np.stack([palette_err(p) for p in palettes], axis=1)
    assign = _smooth_assign(errs, assign, PALETTE_SMOOTHNESS)
    assign, palettes = _unify_background(
        assign, palettes, counts, dist, usable, forced_idx, cand, vt, bid, raw)

    idx_map, shown = _render_assignment(assign, palettes, cand, vt, bid)

    attributes = bytearray(64)
    for by in range(15):
        for bx in range(16):
            value = int(assign[by * 16 + bx])
            index = (by >> 1) * 8 + (bx >> 1)
            shift = 4 * (by & 1) + 2 * (bx & 1)
            attributes[index] |= value << shift

    low = bytearray(64)
    high = bytearray(64)
    for pal_index, palette in enumerate(palettes):
        for slot, colour_index in enumerate(palette):
            if pal_index == 0 and slot < len(FORCED):
                l, h = FORCED[slot][:2]
            else:
                l, h, _ = encode_vt(
                    tuple(int(v) for v in cand[colour_index]))
            low[pal_index * 16 + slot] = l
            high[pal_index * 16 + slot] = h

    mae_vt = np.abs(shown - vt).mean()
    mae_raw = np.abs(shown - raw).mean()
    print(f"boot palette: {len(np.unique(shown.reshape(-1, 3), axis=0))} "
          f"displayed colours, MAE {mae_raw:.2f}/255, "
          f"VT quantisation {mae_vt:.3f}")
    print("boot blocks per palette", np.bincount(assign, minlength=4).tolist())
    return idx_map, attributes, bytes(low), bytes(high), shown


def apply(img: bytearray, src_path: Path,
          preview_path: Path | None = None,
          canvas_path: Path | None = None,
          posterize: int | None = None,
          resample: int = Image.LANCZOS) -> None:
    source = Image.open(src_path).convert("RGB")
    scaled = ImageOps.contain(source, (256, 240), resample)
    canvas = Image.new("RGB", (256, 240), (0, 0, 0))
    canvas.paste(scaled, ((256 - scaled.width) // 2,
                          (240 - scaled.height) // 2))
    if posterize:
        canvas = _posterize_vt(canvas, posterize)
    if canvas_path is not None:
        canvas.save(canvas_path)

    idx_map, attributes, pal_low, pal_high, shown = _quantise(canvas)
    atlases, nt = build_banded_atlases(
        None, None, BANDS, BOUNDARY_IDS, indices=idx_map)
    rle = _rle(bytes(nt.reshape(-1)) + bytes(attributes))
    if len(rle) > 0x4000:
        raise SystemExit(f"boot RLE too large: {len(rle)} bytes "
                         f"(0x06A000 stream must stay below 0x06E000)")
    for band, atlas in enumerate(atlases):
        off = 0x0F4000 + band * 0x2000
        img[off:off + len(atlas)] = atlas
    img[0x06A000:0x06A000 + len(rle)] = rle
    img[0x06E002:0x06E042] = pal_low
    img[0x06E042:0x06E082] = pal_high
    img[0x068094] = 0xE8
    # The scanline table shares its last three bytes with the palette lows.
    img[0x06E000:0x06E005] = bytes((0x2F, 0x30, 0x30, 0x30, 0x00))
    if preview_path is not None:
        Image.fromarray(shown.astype(np.uint8)).save(preview_path)
    print("boot atlases", [len(a) for a in atlases], "rle", len(rle))
