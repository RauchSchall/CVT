#!/usr/bin/env python3
"""Build a boot-art derivative of the production np_final image.

Usage:
    python3 tools/custom_nes/build_boot_variant.py \
        --base custom_rom/np_final_custom_rom.bin \
        --png custom_rom/bin/custom_rom.png \
        --out custom_rom/bin/custom_rom.bin

Only boot-asset group B may differ: band atlases 0x0F4000-0x0FE000,
nametable/attribute RLE at 0x06A000-0x06E000, scanline/palette data
0x06E000-0x06E102, and the boot mode byte $068094. The loader page,
template page, menu, game payloads and reset vector are asserted unchanged.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/custom_nes"))

from build_custom_rom_boot import apply  # noqa: E402
from verify_flash import GROUPS  # noqa: E402

B_RANGES = [r for name, ranges in GROUPS if name == "B" for r in ranges]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--base", type=pathlib.Path, required=True)
    ap.add_argument("--png", type=pathlib.Path, required=True)
    ap.add_argument("--out", type=pathlib.Path, required=True)
    ap.add_argument("--preview", type=pathlib.Path)
    ap.add_argument("--canvas", type=pathlib.Path)
    args = ap.parse_args()

    base = bytearray(args.base.read_bytes())
    img = bytearray(base)
    apply(img, args.png,
          preview_path=args.preview,
          canvas_path=args.canvas)
    changed = [i for i, (a, b) in enumerate(zip(base, img)) if a != b]
    stray = [i for i in changed
             if not any(lo <= i < hi for lo, hi in B_RANGES)]
    if stray:
        raise SystemExit(f"{len(stray)} changed byte(s) outside boot group B; "
                         f"first={[hex(i) for i in stray[:16]]}")
    if not changed:
        raise SystemExit("boot variant did not change any boot-asset byte")
    for name, lo, hi in (
            ("loader", 0xE7E000, 0xE80000),
            ("template", 0xE00000, 0xE02000),
            ("reset vector", 0x07FFFC, 0x080000),
            ("menu code", 0x07E000, 0x07E9A4)):
        if base[lo:hi] != img[lo:hi]:
            raise SystemExit(f"{name} changed; refusing non-boot variant")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(img)
    digest = hashlib.sha256(img).hexdigest()
    print(f"base {args.base} {hashlib.sha256(base).hexdigest()}")
    print(f"out  {args.out} {digest} changed={len(changed)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
