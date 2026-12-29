# FRACTAL and BAD APPLE flash domains (np_final image)

This note records where the two demo rows live in the 16 MiB flash image, how
their loader slots decode to physical addresses, and where their source ROMs
come from. It exists so the two titles can be moved, audited, or repacked
without guessing. Addresses are physical image offsets.

Image: `custom_rom/np_final_castlevania.bin`
sha256 `9d158b3672eda24a9ddcb4740481b664c1483edbde038aab0d002e140325bccd`
(26 menu rows; FRACTAL is third from last).

## Address formula

For a loader slot the program base is

```
prg_base = ((cpu_video >> 4) & 0x0F) << 21 | (group << 13)
```

and the read-only 8 KiB video (pattern) window is

```
video_base = ((cpu_video & 0x0F) << 21) | ((s2018 & 0x70) << 14) | (chr_base << 10)
```

The loader programs `$4100 = cpu_video`, `$410A = group`, `$4107/$4108 =
prg0/prg1`, `$2018 = s2018`, `$2016 = chr_base`, `$2017 = chr_base+2`, and
`$2012-$2015 = chr_base+4..+7`. With `ps=4` the eight 8 KiB program pages map
linearly to `$8000-$FFFF`, so a 32 KiB NROM is one contiguous run at
`prg_base`.

## FRACTAL (third from last)

- Source: <https://github.com/mariogazziro/mandelbrot>
  - file `bin/hello.c.rom` (iNES), copied to `custom_rom/mandelbrot.nes`
  - sha256 `9afd748d0d250c1177c337307bd996f5b03cc3fad9f4061b8ef4ab3fadf2648d`
  - NROM (mapper 0), 32 KiB PRG, 8 KiB **CHR-ROM**, horizontal mirroring,
    reset `$8000`
- Behaviour: the reset clears the palette (`$3F00`, 32 entries of `$0F`) and
  4 KiB of nametables/attributes (`$2000-$2FFF`) before drawing. It then writes
  tile 1 (`|z|` escapes within 16 iterations) over tile 0 on a 32x30 block
  grid, sets palette entry 0 to dark green (`$0A`), and halts in `while(1)`.
  Because it is self-initialising and has real CHR-ROM, it runs on the VT18
  natively (no shim, no snapshot).
- Menu: record 23, gid 243 (reused removed Bionic Commando record gid;
  descriptor copied from Bad Apple), title `FRACTAL`, loader slot 30.
- Settings: `ps=4 group=0x8C cpu_video=23 s2018=0 prg0=0 prg1=1
  chr_base=24 mirror=0x81 reset=$8000`
- **Program domain:** `0x318000-0x31FFFF` (32 KiB). `cpu_video=23` gives the
  high bank `0x200000`; `group=0x8C` gives pages `0x8C-0x8F`, i.e.
  `$8000-$FFFF` linear.
- **Video domain:** `0xE06000-0xE07FFF` (8 KiB CHR-ROM). `cpu_video & 0x0F
  = 7` gives window high `0xE00000`; `chr_base=24` selects banks 24-31 at
  1 KiB each.

## BAD APPLE (second from last)

- Source: <https://github.com/0xagvz/BadApple-NES>
  - `custom_rom/BadApple.nes`
  - sha256 `696a7aabd98a6dfbb0db0eb70fda2e64a356ab1bfd6db4716c518cb9a94f70cc`
  - NROM (mapper 0), 32 KiB PRG, **CHR-RAM (0 KiB CHR)**, reset `$8000`
- Behaviour: a fixed tile set is uploaded once and the animation is carried by
  the nametable. This board has no writable pattern memory, so the loader row
  bakes a static 8 KiB CHR snapshot (tile 0 = `$00`, tile 1 = `$FF`, watermark
  tiles from tile 2) into the read-only video window; the writable 2 KiB video
  RAM carries the frame-to-frame nametable changes.
- Menu: record 24, gid 242, title `BAD APPLE`, loader slot 2 (the removed
  Battle Chess slot).
- Settings: `ps=4 group=0x80 cpu_video=23 s2018=0 prg0=0 prg1=1
  chr_base=8 mirror=0x81 reset=$8000`
- **Program domain:** `0x300000-0x307FFF` (32 KiB). `group=0x80` gives pages
  `0x80-0x83`.
- **Video domain:** `0xE02000-0xE03FFF` (8 KiB static CHR snapshot;
  `chr_base=8`, banks 8-15).

## Neighbouring domains (for context)

The demo rows occupy a contiguous tail of the `0xE0...` video space and of the
`0x30...` program space; nothing else uses these runs:

| region | range | owner |
|---|---|---|
| video | `0xE00000-0xE01FFF` | loader template page |
| video | `0xE02000-0xE03FFF` | BAD APPLE (slot 2, 8 KiB snapshot) |
| video | `0xE04000-0xE05FFF` | HACK.PNG (slot 29, 4 KiB atlas in an 8 KiB window) |
| video | `0xE06000-0xE07FFF` | FRACTAL (slot 30, 8 KiB CHR-ROM) |
| program | `0x300000-0x307FFF` | BAD APPLE (slot 2, 32 KiB) |
| program | `0x310000-0x317FFF` | HACK.PNG (slot 29, 32 KiB) |
| program | `0x318000-0x31FFFF` | FRACTAL (slot 30, 32 KiB) |

`0x200000-0x23FFFF` belongs to the removed Bionic Commando slot, and
`0x340000` upward is the Captain Tsubasa program run, so the three demo
programs above are isolated from the library.

## Reproduce

```
python3 tools/custom_nes/build_hack_viewer.py        # regenerates the HACK.PNG atlas/ROM
python3 tools/custom_nes/build_np_final.py --castlevania-chr
python3 tools/custom_nes/verify_bin_independent.py custom_rom/np_final_castlevania.bin
```

The builder reads `custom_rom/mandelbrot.nes`, `custom_rom/BadApple.nes`, and
`custom_rom/hack.png` directly and writes the domains above. The verifier
compares each row's PRG (and CHR for CHR-ROM rows) against the catalogued
source ROM.
