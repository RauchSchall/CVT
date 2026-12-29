#!/usr/bin/env python3
"""Verify a VT18 flash image against the optional stock oracle.

    verify_flash.py <file>                 size, SHA-256, delta ranges by group
    verify_flash.py <file> <readback>      first mismatching offsets vs read-back
    verify_flash.py <file> --all           list every run, not just the long ones

Groups are the builder stages that produced the custom image:

    A audio patch      NMI hook, cave, PLAYER, PCM sample, APU NOPs, renderer
    B boot artwork     boot atlases, RLE, palettes, band switches
    C erase            the 0xAA fill of unused flash
    D menu patch       list/descriptor/title/cursor rewrites
    E payload          game PRG/CHR, loader, boot strap, reset vector
    F menu pass        menu/background build pass
    G press start      blink cave and bottom-row art
    ? unclassified     a differing byte no group claims (investigate)

Nothing here mutates any image: it is read-only. If the stock reference is
not present, the readback comparison still works and the delta report is
skipped.
"""
from __future__ import annotations

import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
STOCK = ROOT / "QSS_RetroGamer_stock_rom.bin"

# --- group definitions -------------------------------------------------------
# Inclusive-exclusive physical byte ranges.  Order matters: the narrow
# post-pass ranges (G, F) are listed before the wide ranges they sit inside
# (A), so a byte claimed by two groups goes to the most specific one.
GROUPS: list[tuple[str, tuple[tuple[int, int], ...]]] = [
    ("G", (  # out/build_hack_press_start.py
        (0x07C2CC, 0x07C2CF),   # JSR blink cave
        (0x07FD90, 0x07FDC6),   # blink cave
    )),
    ("F", (  # out/build_game_select_submenu.py + out/build_custom_menu_image.py
        (0x06801E, 0x068026),   # screen descriptor
        (0x069212, 0x0698A0),   # reclaimed nametable RLE
        (0x06E082, 0x06E088),   # scanline preload table
        (0x075E00, 0x075E20),   # band table
        (0x07C92B, 0x07C92E),   # JSR cave1
        (0x07CC63, 0x07CC66),   # JSR cave2
        (0x07CDB2, 0x07CDB5),   # JSR cave4 (sprite-0 Y)
        (0x07D26E, 0x07D274),   # JMP cave
        (0x07E557, 0x07E558),   # single-byte patch
        (0x07EB4D, 0x07EB4E),   # single-byte patch
        (0x07ED2E, 0x07F86B),   # icon-clear NOPs + JSR hooks
        (0x07FA39, 0x07FA3C),   # JSR cave3
        (0x07FD00, 0x07FE80),   # caves 1-4 + cursor setup/draw
        (0x0A8000, 0x0BA000),   # preview atlas
        (0x0D0000, 0x0DA000),   # title atlases
    )),
    ("A", (  # audio_patch.patch + audio_theme
        (0x07C2C9, 0x07C400),   # cave + PLAYER
        (0x07CFA9, 0x07CFB0),   # menu $4015 restore immediate
        (0x07FA99, 0x07FA9C),   # NMI hook JMP
        (0x078000, 0x079000),   # renderer opcode bitmap window
        (0x07A100, 0x07A3B0),   # silence_stock_apu NOP sites
        (0x07A7B0, 0x07A810),   # silence_stock_apu NOP sites
        (0x07FCA0, 0x07FCF0),   # renderer bracket $411C immediates
        (0x5EC000, 0x6C0000),   # PCM sample banks
    )),
    ("B", (  # boot_assets.apply
        (0x0F4000, 0x0FE000),   # preview-band atlases (5 x 8 KiB)
        (0x06A000, 0x06E000),   # RLE boot image
        (0x06E000, 0x06E102),   # palettes + band-switch table
        (0x068094, 0x068095),
    )),
    ("C", (  # final_build erase (also matched by content, see classify)
        (0x000000, 0x050000),   # low region erased to 0xAA
    )),
    ("D", (  # final_build.patch_menu
        (0x0681CD, 0x0681D6),   # descriptor count / layout
        (0x0682AF, 0x068350),   # list-0 records
        (0x0686F9, 0x06C1E0),   # title string pool
        (0x06C22A, 0x06E000),   # descriptor table
        (0x06CF26, 0x06DD00),   # legacy catalogue clear
        (0x07FF00, 0x07FF30),   # cursor rows
    )),
    ("E", (  # game payload + loader + strap
        (0x200000, 0x6C0000),   # game PRG
        (0xA00000, 0x1000000),  # game CHR + loader + vectors
        (0x07E9A4, 0x07EA94),   # X1 strap stub (final_build, 240 bytes)
        (0x07FFFC, 0x080000),   # reset vector
        (0x17E1B0, 0x17E1FC),   # strap_boot high-block entry (bootstrap+trampoline)
    )),
]

GROUP_ORDER = "ABCDEFG?"


def classify(offset: int, stock_byte: int, image_byte: int) -> str:
    # Content beats range: final_build starts every image as 0xAA and only
    # rewrites what it needs, so "custom erased, stock had data" is group C
    # wherever it lands.
    if image_byte == 0xAA and stock_byte != 0xAA:
        return "C"
    for name, ranges in GROUPS:
        for lo, hi in ranges:
            if lo <= offset < hi:
                return name
    return "?"


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def diff_groups(stock: bytes, image: bytes) -> list[tuple[int, str]]:
    """Per-byte (offset, group) for every differing offset."""
    out = []
    for i, (x, y) in enumerate(zip(stock, image)):
        if x != y:
            out.append((i, classify(i, x, y)))
    return out


def absorb_erased_gaps(diffs: list[tuple[int, str]]) -> list[tuple[int, str]]:
    """Fold short erased (C) islands into the group that surrounds them.

    A payload written over an erased image leaves single 0xAA bytes where its
    own data had a gap.  Counting those as erase fragments the report into
    tens of thousands of one-byte runs; they belong to the payload.
    """
    groups = [g for _, g in diffs]
    i = 0
    while i < len(groups):
        if groups[i] != "C":
            i += 1
            continue
        j = i
        while j < len(groups) and groups[j] == "C":
            j += 1
        left = groups[i - 1] if i > 0 else None
        right = groups[j] if j < len(groups) else None
        if j - i <= 4 and left is not None and left == right and left != "?":
            for k in range(i, j):
                groups[k] = left
        i = j
    return [(off, g) for (off, _), g in zip(diffs, groups)]


def cluster(diffs: list[tuple[int, str]], gap: int = 64) -> list[tuple[int, int, int, str]]:
    """Merge differing offsets into runs of one group.

    Returns (start, end_exclusive, differing_bytes, group).
    """
    if not diffs:
        return []
    out = []
    start = prev = diffs[0][0]
    cur = diffs[0][1]
    n = 1
    for off, g in diffs[1:]:
        if off > prev + gap or g != cur:
            out.append((start, prev + 1, n, cur))
            start, cur, n = off, g, 1
        else:
            n += 1
        prev = off
    out.append((start, prev + 1, n, cur))
    return out


def print_report(path: Path, show_all: bool) -> bytes:
    data = path.read_bytes()
    print(f"file     {path}")
    print(f"size     {len(data)}")
    print(f"sha256   {sha256(data)}")
    if not STOCK.is_file():
        print(f"(stock oracle {STOCK} missing; skipping delta)")
        return data
    stock = STOCK.read_bytes()
    if len(stock) != len(data):
        raise SystemExit(f"size mismatch: stock {len(stock)} vs image {len(data)}")

    diffs = absorb_erased_gaps(diff_groups(stock, data))
    runs = cluster(diffs)
    total = sum(n for _, _, n, _ in runs)
    print(f"vs stock {STOCK.name}: {total} bytes differ in {len(runs)} runs")

    counts: dict[str, int] = {}
    for _, _, n, g in runs:
        counts[g] = counts.get(g, 0) + n
    for g in GROUP_ORDER:
        if g in counts:
            print(f"  group {g}: {counts[g]} bytes")

    shown = runs if show_all else [r for r in runs if r[2] >= 32]
    hidden = len(runs) - len(shown)
    for lo, hi, n, g in shown:
        span = "" if n == hi - lo else f"  (span 0x{hi - lo:X}, {hi - lo - n} unchanged)"
        print(f"  0x{lo:06X}-0x{hi:06X}  {n:8d}  group {g}{span}")
    if hidden:
        print(f"  ... {hidden} shorter runs omitted (use --all)")
    return data


def print_readback(image: Path, readback: Path) -> None:
    a = image.read_bytes()
    b = readback.read_bytes()
    stock = STOCK.read_bytes() if STOCK.is_file() else None
    print(f"\nreadback {readback}")
    print(f"size     {len(b)}  sha256 {sha256(b)}")
    if len(a) != len(b):
        print(f"SIZE MISMATCH: image {len(a)} vs readback {len(b)}")
    n = min(len(a), len(b))
    mism = [i for i in range(n) if a[i] != b[i]]
    if not mism:
        print("readback matches the image byte-for-byte" if len(a) == len(b)
              else "common prefix matches; lengths differ")
        return
    print(f"{len(mism)} mismatching bytes; first offsets")
    print("  (group is against the stock oracle: which stage wrote this sector)")
    for i in mism[:40]:
        g = classify(i, stock[i], a[i]) if stock is not None else "?"
        print(f"  0x{i:06X}  image {a[i]:02X} readback {b[i]:02X}  group {g}")
    if len(mism) > 40:
        print(f"  ... {len(mism) - 40} more")


def main() -> None:
    args = [a for a in sys.argv[1:] if a != "--all"]
    show_all = "--all" in sys.argv[1:]
    if not args:
        print(__doc__)
        raise SystemExit(2)
    image = Path(args[0])
    print_report(image, show_all)
    if len(args) > 1:
        print_readback(image, Path(args[1]))


if __name__ == "__main__":
    main()
