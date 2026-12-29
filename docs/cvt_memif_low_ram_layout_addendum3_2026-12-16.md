# CVT memory-interface low-RAM / ext-SRAM shim layout (Addendum 3, 2026-12-16)

Image described: `custom_rom/np_launch12.bin`
SHA-256 `9b43e3d554db485d2211cc98cdf591322d754623734e7ddfd1d530169085ba8b`
(diagnostic build, not flashed).  Layout metadata:
`research/evidence/memif_low_ram_layout_2026-12-16.json` and
`custom_rom/np_launch12.layout.json`.  Evidence labels: **HW-OBSERVED**,
**CVT-MEASURED**, **INFERENCE**, **UNPROVEN**.

This is the Addendum 3 successor to
`docs/cvt_memif_low_ram_layout_2026-12-16.md` (the flashed `95197d62` layout).
It removes all shim code and state from the stack page, moves shims with safe
ext-SRAM free pages to external SRAM `$6000-$7FFF` (HW-OBSERVED real 8 KiB
RAM; code execution from `$6100` HW-OBSERVED in np9), and records the strong
proof status of titles that stay in low RAM.

## Per-slot placement (all <$0800 positions exclude `$0100-$01FF`)

| Slot | Title | Path | Placement |
|---:|---|---|---|
| 2 | Battle Chess | MMC1 simple8 | ext SRAM `$6200-$6299` (code+state) |
| 3 | Bionic Commando | MMC1 simple8 | low RAM `$06BA-$0753` (non-stack; **proof FAIL** below) |
| 6 | Castlevania | UxROM | low RAM `$07CF-$07EE` |
| 7 | Chessmaster | MMC1 complexboth | low RAM `$0200-$02CD` |
| 8 | Chip 'n Dale 2 | MMC1 complexboth | code in fixed-bank ROM padding; state ext SRAM `$6200-$6204` |
| 9 | Contra GS | VRC2b | ext SRAM `$6200-$627E` |
| 10 | Dragon Warrior | MMC1 complexboth | ext SRAM `$7A00-$7ACD` |
| 13 | Indiana Jones | UxROM+XY | ext SRAM `$6200-$6231` |
| 15 | Maniac Mansion | MMC1 simple8 | ext SRAM `$7F00-$7F99` (only free page) |
| 16 | Mega Man | UxROM | ext SRAM `$7A00-$7A1F` |
| 17 | Metal Gear | UxROM | ext SRAM `$6200-$621F` |
| 18 | Metroid | MMC1 simple8 | low RAM `$04B6-$04DF`, `$068E-$06FD` (**proof FAIL** below) |
| 25 | Solar Wars | CNROM | ext SRAM `$6200-$6250` |
| 28 | Tetris | MMC1 simple4 | low RAM `$0755-$07EE` (page-7 tail) |

All other library rows (NROM/MMC3 no shim) use no shim template.  No code or
state remains in `$0100-$01FF`; the unit test
`tests/test_custom_loader_table.py::test_low_shims_avoid_stack_page_and_diagnostic_sentinels`
and `verify_bin_independent.py` enforce this.

## External SRAM placement evidence

`research/evidence/memif_ext_sram_audit_2026-12-16.json` records, per shim
title, the 3600-frame `cvt_survey --ext-ram-watch --footprint` game/menu use
of `$6000-$7FFF`, free 256-byte pages, and the chosen base.  Caveat: this is
a bounded **CVT-MEASURED** survey; ext placements are **INFERENCE**, not
individually hardware-proven.  Key constraints:

- Bionic Commando and Metroid write the full 8 KiB ext range during their
  own setup (Bionic 8192 writes; Metroid 8192 writes), so no ext base is safe
  for them; they stay in low RAM.
- Maniac Mansion writes `$6000-$72D8` and `$7EDC-$7EE3`; only page `$7F00`
  is free (256 B), and its 206-byte shim fits exactly there.
- Dragon Warrior uses `$6000-$66xx`; Mega Man reads `$67xx/$6Bxx/$6Dxx/$70xx`;
  both get `$7A00`.
- Metal Gear's 3600-frame ext watch is 0/0; it is placed at `$6200` because
  its low-RAM random run found a game clear loop over pages 2-7.
- Solar Wars, Battle Chess, Indiana Jones, Chip 'n Dale 2, Contra GS have
  no game ext accesses outside the menu baseline; `$6200` is free in the
  full run footprint.

### Low RAM vs ext SRAM: which is safer per title

- **Ext SRAM is safer** for slots 2/8/9/10/13/15/16/17/25: the chosen page is
  untouched in the full menu+game ext footprint, the game's low-RAM clear
  loops and variables cannot reach it, and hardware has proven the SRAM
  exists (8K) and can execute code from it.  The residual risk is that the
  specific relocation/execution is CVT-MEASURED/INFERENCE, not
  hardware-tested, and Maniac Mansion's single free page `$7F00` is a tight
  page-boundary margin.
- **Low RAM with strong proof passes** for Castlevania, Chessmaster and
  Tetris: no game-PC write reached the protected bytes in 12000 randomized
  frames under full4k and mirror2k.  Castlevania/Tetris do not touch ext SRAM
  in the survey and could also move there later; Chessmaster actively uses
  `$6100-$6BFF` ext RAM, so keeping it in its proven non-stack low hole is
  safer than an ext page unless a longer run proves a free page.
- **Neither placement is safe yet** for Bionic Commando and Metroid: their
  games clear/use all low pages and all 8 KiB ext SRAM, and randomized play
  still hits protected bytes.  They are blocked, not proven.

## Clear-loop patches and dependencies

Titles that depend on patched clear loops in this layout:

1. **Bionic Commando (slot 3)** — two patches:
   - original clear call end page 7→5 (keeps pages 6/7);
   - second clear routine at `$DFC4` (clears `$0536-$07FF`) replaced by a
     JMP to a 76-byte ROM stub that clears the same range **except**
     `$06BA-$0753`.
2. **Metroid (slot 18)** — reset clear at `$C03F` starts at page 3 instead
   of page 7, clearing pages 3 and 2 only; loader already cleared pages 4-7
   before template copy, and the shim occupies pages 4/6.  The ext clear
   (`$7F..$60`) is left unchanged.

All patches formerly used for slots 2/8/9/10/13/15/16/25 were removed once
those shims moved to external SRAM; their games clear normally.  Other
low-RAM shim titles (Castlevania, Chessmaster, Tetris) have no binary clear
patch.

## Stronger proof for low-RAM titles

Per Addendum 3 §4, bounded 3600-frame survey is not sufficient.  Evidence:

- Static store scan: `tools/custom_nes/low_ram_store_scan.py` scans the
  complete PRG of each low-RAM shim title for store instructions whose
  absolute/absolute-indexed targets can overlap protected ranges; output is
  `research/evidence/memif_low_ram_store_scan_2026-12-16.json` (labelled
  **HEURISTIC** for raw linear-sweep data false positives).  Indirect store
  encodings are counted for dynamic confirmation.
- Long randomized-input run: 12000 post-launch frames with a deterministic
  858-event random controller script (seeds 20261216) under both full4k and
  mirror2k, plus a new cvt `--low-watch LO-HI,...` option that records any
  game-PC (`$8000-$FFFF`) write after handoff into the protected ranges.
  Results: `research/evidence/memif_low_ram_proof_2026-12-16.json`.

| Title | 12000-frame result | low-watch violations | Status |
|---|---|---|---|
| Castlevania | 0 faults | 0 | **PASS** |
| Chessmaster | 0 faults | 0 | **PASS** |
| Tetris | 0 faults | 0 | **PASS** |
| Bionic Commando | fault at frame 2249 (shim overwritten) | 14 (frames 2240-2249) | **FAIL / BLOCKED** |
| Metroid | faults at 2787/5151 | 8 | **FAIL / BLOCKED** (protected bytes written) |

Bionic/Metroid therefore remain UNPROVEN even after the clear-loop patches;
the next step is relocation/further patching or converting/removing their
shim rows, not a hardware flash.  This is exactly why the release candidate
excludes shim rows other than the hardware-proven Solar Wars row (and notes
Solar's ext relocation as new/untested).

## Gates (CVT-MEASURED, np_launch12 and primary evidence)

- `verify_bin_independent.py custom_rom/np_launch12.bin`: PASS, 37 rows,
  sha `9b43e3d5…`.
- `launch_identity_gate.py`: 37/37 full4k and 37/37 mirror2k.
- `launch_contract_gate.py`: PASS; `launch_slot_alias_gate.py`: full4k
  37/37, mirror2k 37/37; legacy 1dd2 36/37 mismatch under mirror2k.
- 29-title survey 3600 frames: 29/29 `menu_ok`, 0 faults under full4k and
  mirror2k.
- Diagnostic disjointness assertions pass; T1/T5 code mapping, P2 low
  template and count-coded B3/B4 protocol are in
  `custom_rom/np_launch12.probe.json`.
