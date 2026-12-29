#!/usr/bin/env python3
"""Shared VT18 boot-art helpers (palette encoding and banded atlases).

Extracted from the production boot-art builder so derivative builds do not
depend on the retired research/experiment tree.
"""
from __future__ import annotations

import math

import numpy as np

def vt_rgb(phase, lum, chroma):
    if (lum < ((chroma + 1) >> 1)
            or lum > 15 - (chroma >> 1)):
        alt_phases = (13, 7, 8, 9, 10, 11, 12, 1,
                      2, 3, 4, 5, 6, 0, 14, 15)
        alt_offsets = (-5, -5, -5, -5, -5, -5, -5, -5,
                       -5, -5, -5, -5, 0, -5, -5, -5)
        phase_offset = -11.0 + alt_offsets[phase]
        phase = alt_phases[phase]
        chroma = 16 - chroma
        lum = (lum - 8) & 0x0F
    else:
        phase_offset = -11.0
    y = (lum - 4) / 9.625
    c = chroma / 18.975
    angle = math.radians((phase - 2) * 30.0 + phase_offset)
    if phase == 0 or phase > 12:
        c = 0.0
    if phase == 0:
        y += chroma / 18.975
    if phase == 13:
        y -= chroma / 18.975
    if phase >= 14:
        y = 0.0
    v = math.sin(angle) * c * 1.05
    u = math.cos(angle) * c * 1.05
    r = max(0.0, min(1.0, y + 1.14 * v))
    g = max(0.0, min(1.0, y - 0.5807 * v - 0.3940 * u))
    b = max(0.0, min(1.0, y + 2.0290 * u))
    return (int(r * 255), int(g * 255), int(b * 255))

def encode_vt(rgb):
    best = None
    for phase in range(16):
        for lum in range(16):
            for sat in range(16):
                c = vt_rgb(phase, lum, sat)
                d = ((c[0] - rgb[0]) ** 2 + (c[1] - rgb[1]) ** 2
                     + (c[2] - rgb[2]) ** 2)
                if best is None or d < best[0]:
                    best = (d, phase, lum, sat, c)
    _, phase, lum, sat, c = best
    low = (phase & 0x0F) | ((lum & 0x03) << 4)
    high = ((lum >> 2) & 0x03) | ((sat & 0x0F) << 2)
    return low, high, c

def _rle(data):
    out = bytearray()
    i = 0
    while i < len(data):
        run = 1
        while i + run < len(data) and data[i + run] == data[i] and run < 127:
            run += 1
        if run >= 3:
            out += bytes([run, data[i] ^ 0xFF]); i += run; continue
        lit = bytearray()
        while i < len(data) and len(lit) < 127:
            run = 1
            while i + run < len(data) and data[i + run] == data[i] and run < 127:
                run += 1
            if run >= 3:
                break
            lit.append(data[i] ^ 0xFF); i += 1
        out.append(0x80 | len(lit)); out += lit
    out.append(0)
    return bytes(out)

def _atlas(patterns):
    out = bytearray(256 * 32)
    for t, pat in enumerate(patterns):
        p = pat.reshape(8, 8)
        for r in range(8):
            p1 = p2 = p6 = p7 = 0
            for c in range(8):
                v = int(p[r, c]) & 15
                bit = 7 - c
                p1 |= ((v & 1) << bit)
                p2 |= (((v >> 1) & 1) << bit)
                p6 |= (((v >> 2) & 1) << bit)
                p7 |= (((v >> 3) & 1) << bit)
            out[t * 32 + 2 * r] = p1
            out[t * 32 + 2 * r + 1] = p6
            out[t * 32 + 16 + 2 * r] = p2
            out[t * 32 + 16 + 2 * r + 1] = p7
    return bytes(out)

def build_banded_atlases(arr, colors, bands, boundary_ids,
                          font_atlas=None, font_bands=(), cursor_id=None,
                          cursor_pattern=None, font_reserve=92,
                          reserved_ids=(), indices=None):
    """Build per-band atlases with duplicated boundary rows.

    Each raster band keeps its own 256-pattern atlas, but the first tile row
    of the next band is also stored in the current atlas at the same IDs.
    The bank-switch IRQ can then straddle a scanline without changing any
    visible pattern: both adjacent atlases render that row identically.

    ``indices`` supplies a ready-made 4-bit pattern map (one palette lookup
    per pixel); when omitted the map is derived from ``arr``/``colors``.
    """
    if indices is None:
        flat = arr.reshape(-1, 3).astype(int)
        d = ((flat[:, None, :] - colors[None, :, :]) ** 2).sum(axis=2)
        idx = d.argmin(axis=1).reshape(240, 256).astype(np.uint8)
    else:
        idx = np.asarray(indices, dtype=np.uint8)
        if idx.shape != (240, 256):
            raise ValueError("indices must be a 240x256 pattern map")
    nt = np.zeros((30, 32), dtype=np.uint8)
    atlases = []

    def row_tiles(row):
        return [idx[row * 8:(row + 1) * 8, x * 8:(x + 1) * 8].reshape(64)
                for x in range(32)]

    for bi, (r0, r1) in enumerate(bands):
        if bi in font_bands:
            reserved = (set(range(0, font_reserve))
                        if isinstance(font_reserve, int)
                        else set(font_reserve))
        else:
            reserved = set()
        reserved.update(reserved_ids)
        if cursor_id is not None:
            reserved.add(cursor_id)
            reserved.add(cursor_id + 1)
        atlas = bytearray(font_atlas if (font_atlas is not None
                                          and bi in font_bands)
                          else bytes(0x2000))
        used = set(reserved)

        def put(ids, tiles, mapping):
            for pos, tile in enumerate(tiles):
                key = tile.tobytes()
                if key in mapping:
                    continue
                tid = ids + len(mapping)
                mapping[key] = tid
                used.add(tid)
                pat = _atlas([tile.reshape(8, 8)])[:32]
                atlas[tid * 32:tid * 32 + 32] = pat

        start_map = {}
        if bi > 0:
            ids = boundary_ids[r0]
            start_map = {}
            put(ids, row_tiles(r0), start_map)
        next_map = {}
        if bi + 1 < len(bands):
            nrow = bands[bi + 1][0]
            put(boundary_ids[nrow], row_tiles(nrow), next_map)

        own_map = {}
        own_rows = range(r0 + (1 if bi > 0 else 0), r1)
        seen = set(start_map) | set(next_map)
        own_tiles = []
        for row in own_rows:
            for tile in row_tiles(row):
                key = tile.tobytes()
                if key not in seen:
                    seen.add(key)
                    own_tiles.append(tile)
        free = [i for i in range(256) if i not in used]
        if len(own_tiles) > len(free):
            raise SystemExit(f"band {r0}-{r1}: {len(own_tiles)} tiles, "
                             f"{len(free)} free IDs")
        for pos, tile in enumerate(own_tiles):
            tid = free[pos]
            own_map[tile.tobytes()] = tid
            pat = _atlas([tile.reshape(8, 8)])[:32]
            atlas[tid * 32:tid * 32 + 32] = pat

        if cursor_id is not None and cursor_pattern is not None:
            atlas[cursor_id * 32:cursor_id * 32 + 32] = _atlas(
                [cursor_pattern])[:32]

        for row in range(r0, r1):
            mapping = start_map if (row == r0 and bi > 0) else own_map
            for x, tile in enumerate(row_tiles(row)):
                key = tile.tobytes()
                tid = mapping.get(key)
                if tid is None:
                    tid = start_map.get(key, next_map.get(key))
                nt[row, x] = tid
        atlases.append(bytes(atlas))
    return atlases, nt
