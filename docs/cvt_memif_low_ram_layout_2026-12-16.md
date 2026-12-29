# CVT memory-interface low-RAM layout (2026-12-16)

> **Addendum 3 update (2026-12-16):** this document records the historical
> `np_launch11.bin` (`95197d62…`) layout that was flashed and then run on
> hardware.  It is superseded for new candidates by
> `docs/cvt_memif_low_ram_layout_addendum3_2026-12-16.md`: the stack-page
> shims are removed, extensible ext-SRAM placements are used for slots
> 2/8/9/10/13/15/16/17/25, and Bionic/Metroid are recorded as failing the
> stronger randomized-input proof.  The `95197d62` hardware run gave P1 T1
> FAIL/T1b FAIL/T2 class4 8K/T3 PASS/T4 PASS; see
> `docs/cvt_memif_addendum3_results_2026-12-16.md`.

Image: `custom_rom/np_launch11.bin`
SHA-256 `95197d62ec444fde97986d7b86da4939cf6bc1c493ae84192e16517c4404d166`
(diagnostic build, `--beacons`; not flashed). Machine-readable layout:
`research/evidence/memif_low_ram_layout_2026-12-16.json`.

## Why the previous low launch layout still failed

The 7ef60b17 image moved only the slot/parameters/launch blobs below `$0800`;
its shims and state stayed at `$0800+`. The 2026-12-16 low attempt first put
common shim/state blocks at `$0400-$07FE`, which faulted on the shim rows.
Root cause (CVT-MEASURED + static disassembly): the games own all 2 KiB of NES
low RAM. Their startup clear loops zero every page (and e.g. Tetris also builds
title data at `$0700+`), overwriting common shim regions. A fixed low region
cannot survive; each title's shim must be placed in that title's own unused
bytes below `$0800`, and the title's startup clear must be redirected away
from those bytes.

## Per-mapper byte budget (before -> after)

The old upper-RAM layout was `$0800-$08BF` state/helpers and
`$0A20-$0EFF` shims. Sizes measured by `mapper_shim.build()`:

| Mapper | old code (bytes) | old state | new compact code | new state | new total |
|---|---:|---:|---:|---:|---:|
| MMC1 (simple: reg0/reg3 only, 8K or 4K fixed CHR) | 436 | 11 | 151 | 3 | 154 |
| MMC1 (complex both CHR modes) | 436 | 11 | 201 | 5 | 206 |
| UxROM (A entry / plus X,Y entries) | 50 | 0 | 32 / 50 | 0 | 32 / 50 |
| CNROM | 81 | 0 | 81 | 0 | 81 |
| VRC2b (Contra: update + p0y/p0a/p1y/p1a + mod-32 table) | 603 (377+131+64+31 incl. table/aperture) | ~40 | 125 | 2 | 127 |

MMC1 simple variants drop unused X/Y entry stubs and the unused second CHR
mode; complex variants use a table-driven CHR loop, and the redundant
`AND #$3F` in PRG mapping was removed (REG3 is already masked to 5 bits).
VRC2b now uses Contra's own `$07F0-$07F7` shadow and a compact pairwise CHR
handler instead of 16 nibble entries plus the 131-byte fallback heuristic;
the mod-32 table is collision-free for the 12 traced composite sets.

New per-slot placements (all destinations below `$0800`):

| Slot | Title | Kind | Destinations / state |
|---:|---|---|---|
| 2 | Battle Chess | MMC1 simple8 | core `$016D-$01B3`, chr `$01B4-$01CA`, ctrl `$01CB-$01E1`, prg `$04FE-$050F`, helpers `$0510-$051F`, state `$0520-$0522` |
| 3 | Bionic Commando | MMC1 simple8 | core `$06BA-$0700`, chr `$0701-$0717`, ctrl `$0718-$072E`, prg `$072F-$0740`, helpers `$0741-$0750`, state `$0751-$0753` |
| 6 | Castlevania | UxROM | `$0100-$011F` |
| 7 | Chessmaster | MMC1 complexboth | entry `$0228-$024B`, chr `$0200-$0227`, scan `$024C-$0267`, common `$0268-$0280`, ctrl `$0281-$0297`, prg `$0298-$02A9`, helpers `$02AA-$02B9`, resetdone `$02BA-$02C8`, state `$02C9-$02CD` |
| 8 | Chip 'n Dale 2 | MMC1 complexboth | code 201 B in the title's existing fixed-bank `$FF` free run; low state `$01A0-$01A4` |
| 9 | Contra GS | VRC2b | p0y `$01C0-$01C8`, p1y `$01C9-$01D1`, update `$073F-$076A`, table `$076B-$078A`, p0a `$078B-$079B`, p1a `$079C-$07A9`, state `$07AA-$07AB` |
| 10 | Dragon Warrior | MMC1 complexboth | resetdone `$00A3-$00B1`, chr `$0108-$012F`, entry `$0130-$0153`, scan `$0154-$016F`, common `$0170-$0188`, ctrl `$0189-$019F`, prg `$01A0-$01B1`, helpers `$01B2-$01C1`, state `$01C2-$01C6` |
| 13 | Indiana Jones | UxROM+XY | main `$00F5-$0114`, X `$0115-$011D`, Y `$011E-$0126` |
| 15 | Maniac Mansion | MMC1 simple8 | core `$0100-$0146`, chr `$0147-$015D`, ctrl `$015E-$0174`, prg `$0175-$0186`, helpers `$0187-$0196`, state `$0197-$0199` |
| 16 | Mega Man | UxROM | `$0181-$01A0` |
| 17 | Metal Gear | UxROM | `$0100-$011F` |
| 18 | Metroid | MMC1 simple8 | core `$0110-$0156`, chr `$0157-$016D`, ctrl `$016E-$0184`, prg `$0185-$0196`, helpers `$0197-$01A6`, state `$01A7-$01A9` |
| 25 | Solar Wars | CNROM | `$00B0-$0100` |
| 28 | Tetris | MMC1 simple4 | core `$0755-$079B`, chr `$079C-$07B2`, ctrl `$07B3-$07C9`, prg `$07CA-$07DB`, helpers `$07DC-$07EB`, state `$07EC-$07EE` |

`$0300-$03FF` is reserved for the loader launch blob/parameter block and is
never used by a low shim. Chip's 201-byte complex shim could not be packed
into its fragmented low-RAM holes (223 free bytes in runs <=60); it remains
in the title's existing fixed-bank ROM padding while its mutable state is in
low RAM `$01A0-$01A4`. It does not touch RAM above `$07FF` (see footprint
below).

## Loader/template mechanism and clear-loop patches

- The loader no longer copies high shims on library rows. One 8 KiB template
  page at physical `$E00000` (flash, high-bank page 0) holds every slot's
  block bytes plus the P2 diagnostic row's legacy high template. The loader
  copies only the selected slot's segments with `copy_low_templates`; its
  private copy scratch is `$92-$98` (not used by any low layout and not
  aliased by the P2 high template under mirror2k), cleared after copying.
- The loader dispatch vector moved from `$08CA/$08CB` to `$03EA/$03EB`; game
  rows therefore make no upper-RAM writes on the loader path, including under
  mirror2k. (The P2 probe row keeps the legacy high-RAM template as the
  deliberately probe-only path.)
- Each title's startup clear is redirected away from its protected bytes
  (recorded as declared PRG patches in the layout JSON):
  Battle pages 1/4/5 stores -> page0; Bionic generic clear end page 7->5;
  Chip page1 store -> page0; Contra page7 clear start `Y=$DF -> $3E` (keeps
  `$0700-$073E` cleared); Dragon page0 store NOP; Indiana page0 store NOP;
  Maniac page1 store -> page0; Mega Man page-loop start page1->2; Solar clear
  loop replaced by a small ROM stub clearing pages 7..2 and stopping before
  pages 0/1. Other checks: Castlevania/Metal Gear/Chessmaster/Metroid have no
  clear-loop writes into their protected bytes.
- Game PRG JSR targets are migrated to each title's low entry labels; unused
  MMC1 reg1/reg2 calls (always writing 0) are NOPed. Verifier
  `verify_bin_independent.py` reads the layout JSON and passes 37 rows; it
  checks template bytes, destination bounds (below `$0800` for slots 0-28),
  and all declared PRG patches.

## Gate results (CVT-MEASURED)

| Gate | Result |
|---|---|
| `verify_bin_independent.py custom_rom/np_launch11.bin` | PASS, 37 rows, sha `95197d62…` |
| launch identity default | 37/37 pass |
| launch identity `--ram-decode mirror2k` | 37/37 pass |
| 29-title survey default 3600 frames | 29/29 menu_ok, 0 faults |
| 29-title survey `--ram-decode mirror2k` 3600 frames | 29/29 menu_ok, 0 faults |
| `launch_slot_alias_gate.py` | full4k 37/37, mirror2k 37/37; legacy 1dd2 36/37 mismatch under mirror2k |
| `--ram-decode mirror1k` | Stock 240 and every stock-menu image fault at boot (CPU `$7`); documented as a degenerate alias model, not survivable. |
| Addendum 2 diagnostics | B3/B4/B5 implemented; B1–B5 predictions in `docs/cvt_memif_predictions_2026-12-16.md`; P1 is 1080 bytes incl. T1b; template 2964 bytes. |

## Footprint proof

The below-`$0800` launch layout itself is unchanged: all loader/shim/state
destinations for library rows are `< $0800`, the loader dispatch vector is
`$03EA/$03EB`, and the non-beacon release build writes no image-owned RAM
above `$07FF` on a library row (the historical
`research/evidence/memif_low_ram_footprint_2026-12-16.json` records that
release/2026-12-16 footprint for the earlier `002a4a07` image). The
**Addendum 2 diagnostic** candidate (`--beacons`, `95197d62…`) deliberately
adds B3 sentinel writes/reads at `$08CE-$0FCE` and `$03FC` on every row and
B1/B2/B4 beep paths; those diagnostic reads/writes are the test itself, not
launch state. Residual high-RAM accesses on game rows outside B3 are the
stock game-payload accesses already present in the titles: Captain Tsubasa
(128 read-before-write reads at `$0800+`), Castlevania (one write `$0800`),
Mega Man (150 reads at `$0F0F+`), and Super Mario Bros. 3 (1794 reads at
`$18FE+`). The P2 probe row also deliberately performs the legacy high-RAM
shim copy/T1 `$0800/$0FFF` writes.
