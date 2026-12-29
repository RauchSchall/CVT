# Zero-flash hardening of the custom bin (2026-12-12 night)

Goal: shrink what only silicon can tell us before the one flash. cvt passing is not evidence by itself, because
cvt supplies things the board may not (8 KiB external CHR-RAM, 8 KiB SRAM, a flat 4 KiB RAM, an MMC3-shaped
aperture whose D5/selector behaviour is an inference). Each task below turns one such assumption into a switch,
or checks the bin without trusting the builder.

Evidence labels everywhere: HW-OBSERVED / IMAGE-PROVEN / A9-PRINTED / INFERENCE / UNDETERMINED.

## 1. Calibrate gates on the proven-good side first
A pessimistic gate is only valid if everything known to work on silicon still passes it: the 240 stock titles
(QSS_RetroGamer_stock_rom.bin, 240/240 digest unchanged) and the six working custom titles (Alien 3, Batman, SMB3,
Bomberman, Mario 1, Bomberman rows). Run every new gate on those first. A gate that breaks them is refuted and
must not drive a fix (this is what G2 should have failed: probe T1 passed on hardware).

## 2. Inference-flip sweep
Collect every INFERENCE / UNDETERMINED item from docs/FROZEN_MODEL.md and the "inference" comments in
cvt/src/machine_bus.cpp and program_memory.cpp. Give each one a switch that selects the alternative reading, then
run the menu and all 31 titles under each flip. Output a title x flip table. A title that only passes under one
reading is at risk and is ranked. Known flips to include:
- aperture `$8000` write: D5 kept (current) vs taken from the write;
- external SRAM model: `external_ram_available()` is `($410D & 0x0F) != 0x0A`, which is an invented rule, not A9.
  Add `--sram=none|2k|4k|8k` (2k/4k mirrored through $7FFF);
- external CHR-RAM absent (G4), runtime direct `$4107-$410A` writes ignored (G3);
- `$A000` mirroring polarity inverted (MMC3 vs `$4106`);
- reads of write-only registers ($4100-$411F, $2010-$201F) return open bus;
- TSYNEN precedence, `$411C` unproven values.

## 3. SRAM: the probe already hints at a small or mirrored chip
The probe executed code from SRAM at $6100 and T4/T5 passed, so some SRAM works. T2 wrote $5A@$6000, $A5@$7000,
$3C@$7FFF and failed. A 4 KiB or smaller chip that mirrors would make the $7000 write overwrite $6000, which fails
T2 even though SRAM exists. cvt gives every title a full 8 KiB. Run the titles that write $6000-$7FFF (Metroid,
Bionic, Battle Chess, Contra GS, Solar Wars) under `--sram=2k|4k|none`. In probe v2 replace T2 with a map test:
write an address-unique byte every 256 B across $6000-$7FFF, read all back, and report size/mirror by pitch.

## 4. Prove games never touch shim RAM
- cvt watchpoint: any write or read by game code (not the shim) to $0800-$0FFF (K at $0F0C, shim state, shadows)
  during the 3,600-frame survey is a failure. Silicon does not mirror $0800 onto $0000 (T1), so a game that relied
  on NES RAM mirroring also breaks; this finds it.
- Static scan per payload for absolute and absolute-indexed operands in $0800-$1FFF.

## 5. Page-3 clear (loader_v2.py as I read it before your latest change; re-check)
The slot is stored to `$03FE` (and the shim mask to `$03FC`) BEFORE `clr_p3`, so the clear wipes them and
`LDA $03FE; TAX` reads 0: every launch jumps to slot 0 (the menu). Fix: stash the slot in a byte outside every
cleared range and every shim footprint (for example `$0F0D`, after checking the current map), clear `$0300-$03FF`
fully before copying the launch blob, then restore `$03FE`/`$03FC` from the stash. Re-run with several seeds and
fill patterns (`--ram-init=random:1..5`, ff, aa, 55). Also run from COLD BOOT through the real menu (random
power-on RAM), not by launching a title directly, since that is the real hand-off. The remaining Bionic/Battle
Chess faults at $8005/$8d2d should then be re-examined, not assumed to be game state.

## 6. Check the bin without trusting the builder
- Identity: for every menu row, payload = source ROM plus the DECLARED patch list; any undeclared byte difference
  fails. Row D (Lode Runner bytes) would have been caught here. Also check slug, menu string and payload hash agree.
- Independent reader: a second implementation (not the builder's code) parses the bin: menu table, launch tables,
  payload extraction, vectors in every bank the title can map.
- Loader-page region map: assert disjoint code (<= $E840), tables ($E840/$E880), per-title routines
  ($E8C0 + i*$40), mask table, K table ($FF00), probe, vectors ($FFFA) for the final row count.
- Per-title patched JSR targets must be a subset of that title's copied shim ranges (catches a shim not copied or a
  wrong mask).

## 7. Timing
The aperture shims cost far more cycles than a direct write (MMC1 CHR refresh is six select/data pairs plus PRG
and mirroring). mapper_shim.py already records VRC's NMI overrunning its sprite-0 split once. Measure worst-case
cycles per shim call, shim cycles per frame and the NMI total against vblank. Then sweep CPU cycle skew (+-5 and
+-10 percent) and scanline-timer offset; titles whose frames change are fragile.

## 8. CPU details
Zero executed unofficial opcodes and zero SED across the survey (cvt opcode_counts), plus a static SED (0xF8)
scan of payload code. The z_e ze06 decimal fixtures are your evidence for how decimal mode behaves.

## 9. CHR-RAM fallback work that does not need hardware
For the ten CHR-RAM titles log every bulk `$2007` upload: source PRG address, PPU destination, length, frame.
Report distinct upload sets per title. Titles with few sets are candidates for CHR-ROM conversion by patching the
upload site to select a baked CHR region; titles with many sets (CHR_RAM_VRWB.md says seven upload different CHR
during play) are not. Mark these rows EXPERIMENTAL in the menu so a dead row is not mistaken for a bad flash.

## Report
Per task: what failed before, what was changed, the title x gate table, any gate refuted by calibration. Update
research/evidence/hw_observations.json. Default cvt behaviour unchanged; all new modes opt-in.
