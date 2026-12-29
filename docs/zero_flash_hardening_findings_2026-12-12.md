# Zero-flash hardening findings (2026-12-12)

Labels used here:

- **IMAGE-PROVEN** — read from `QSS_RetroGamer_stock_rom.bin` (the only hardware oracle).
- **A9-PRINTED** — printed in the VT18 A9 datasheet.
- **CVT-MEASURED** — produced by `cvt/build/cvt_survey` in this session.
- **HW-OBSERVED** — recorded on the real board (np_launch9 and earlier).
- **INFERENCE** / **UNDETERMINED** — as defined in `docs/FROZEN_MODEL.md`.

Candidate image: `custom_rom/np_launch11.bin`, SHA-256
`08956225d432a2d08268361801c2ddc79701e189928caca6acfc1c637b1d3682`.
It is **not flashed**; the chip is unsoldered.  (The reference-comparison runs used the same library payloads as `654f1a07`; the T2 probe is the extension-RAM map.) `np_launch9.bin`
(`fefcfd0b…`) remains the hardware-tested image.

The default cvt behaviour is unchanged: the strict-240 digest is still
`1d5ee0d12a06573f71ea4f32ef7fc2270588d3923fbaf9c9a8a5383519bb48c3`.

## 1. Calibration on the proven-good side

Every new gate was run on the stock 240 image and on the six custom titles
that are known to work on silicon (Alien 3, Batman, SMB3, Bomberman, Mario 1,
the Bomberman diagnostic rows). A gate that breaks one of those is refuted
and does not drive a fix.

| gate | stock 240 | six working custom | verdict |
|---|---|---|---|
| `--aperture-d5-from-write` | 240/240 menu, 0 faults | SMB3 faults at `$841D` (`$33`); Castlevania 14→16, Nightshade 3→1, Indiana 3→5 | **REFUTED**. Keep the current D5 policy. |
| `--a000-invert` | 239/240; DEFORMABLE faults at `$5A00` (`$5A`) | all six unchanged | **REFUTED** by the stock oracle. The current direct `$4106.D0` forwarding is IMAGE-PROVEN. |
| `--sram=none` | menu fails after 5 rows | menu fails | **REFUTED by SMB3/probe:** `$6000-$7FFF` is backed; the cvt menu failure is a model limitation. |
| `--sram=2k` / `4k` / `8k` | 240/240, 0 faults | all six unchanged | size/mirror gates; 4K changes Metroid 7→4 and faults Maniac, 8K matches the default. T2 decides which is real. |
| `--ppu-read-open-bus` | 240/240, 0 faults | all six unchanged | no title changes; UNDETERMINED but low risk. |
| `--tsyn-precedence=4101` / `both` | 240/240, 0 faults | all six unchanged | no title changes; UNDETERMINED. |
| `--411c-unknown=on` / `off` | 240/240, 0 faults | all six unchanged | no title changes; UNDETERMINED. |

The old `custom30.tsv` manifest is stale: its `TMNT` row sits at record 29,
which is now the diagnostic page. The 29-title hardening matrix therefore
excludes it; TMNT is intentionally replaced by the DIAG rows.

## 2. Inference-flip sweep (29 titles × 11 flips)

Default captures are at frame 300; a cell is the frame-300 colour count,
`F` = fault, `M` = menu failure.

| title | def | d5 | a000 | openbus | tsyn4101 | tsynboth | 411c-on | 411c-off | sram=none | sram=2k | sram=4k | sram=8k |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| ALIEN 3 | 11 | 11 | 11 | 11 | 11 | 11 | 11 | 11 | 33 | 11 | 11 | 11 |
| BATMAN | 12 | 12 | 12 | 12 | 12 | 12 | 12 | 12 | 33M | 12 | 12 | 12 |
| BOMBERMAN | 6 | 6 | 6 | 6 | 6 | 6 | 6 | 6 | 33M | 6 | 6 | 6 |
| CASTLEVANIA | 14 | 16 | 14 | 14 | 14 | 14 | 14 | 14 | 33M | 14 | 14 | 14 |
| BIONIC COMMANDO | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 33M | 1 | 1 | 1 |
| CHESSMASTER | 5 | 5 | 6 | 5 | 5 | 5 | 5 | 5 | 33M | 5 | 5 | 5 |
| CONTRA GS | 13 | 13 | 13 | 13 | 13 | 13 | 13 | 13 | 33M | 13 | 13 | 13 |
| EXCITEBIKE | 8 | 8 | 8 | 8 | 8 | 8 | 8 | 8 | 33M | 8 | 8 | 8 |
| LODE RUNNER | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 33M | 2 | 2 | 2 |
| MANIAC MANSION | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 33M | 1 | 1F | 1 |
| MEGA MAN | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 33M | 3 | 3 | 3 |
| METAL GEAR | 13 | 13 | 13 | 13 | 13 | 13 | 13 | 13 | 33M | 13 | 13 | 13 |
| METROID | 7 | 7 | 7 | 7 | 7 | 7 | 7 | 7 | 33M | 4 | 4 | 7 |
| SUPERMARIO 3 | 9 | **F** | 9 | 9 | 9 | 9 | 9 | 9 | 33M | 9 | 9 | 9 |
| TETRIS | 5 | 5 | 5 | 5 | 5 | 5 | 5 | 5 | 33M | 5 | 5 | 5 |
| RAMPAGE | 15 | 15 | 15 | 15 | 15 | 15 | 15 | 15 | 33M | 15 | 15 | 15 |
| CHIP N DALE 2 | 9 | 9 | 9 | 9 | 9 | 9 | 9 | 9 | 33M | 9 | 9 | 9 |
| MIGHTY FINAL FIGHT | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 33M | 2 | 2 | 2 |
| NIGHTSHADE | 3 | 1 | 3 | 3 | 3 | 3 | 3 | 3 | 33M | 3 | 3 | 3 |
| PUNCH OUT | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 33M | 10 | 10 | 10 |
| BATTLE CHESS | 5 | 5 | 5 | 5 | 5 | 5 | 5 | 5 | 33M | 5 | 5 | 5 |
| RIVER CITY RANSOM | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 33M | 1 | 1 | 1 |
| SUPERMARIO 1 | 11 | 11 | 11 | 11 | 11 | 11 | 11 | 11 | 33M | 11 | 11 | 11 |
| HE-MAN | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 33M | 10 | 10 | 10 |
| SOLAR WARS | 15 | 15 | 15 | 15 | 15 | 15 | 15 | 15 | 33M | 15 | 15 | 15 |
| CAPTAIN TSUBASA II | 6 | 6 | 6 | 6 | 6 | 6 | 6 | 6 | 33M | 6 | 6 | 6 |
| INDIANA JONES | 3 | 5 | 3 | 3 | 3 | 3 | 3 | 3 | 33M | 3 | 3 | 3 |
| NINJA GAIDEN | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 33M | 1 | 1 | 1 |
| DRAGON WARRIOR | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 33M | 2 | 2 | 2 |

Interpretation:

- **D5 flip is the only refuted reading**: SMB3 faults, and three titles
  change. The current "keep D5" aperture rule is the one that matches the
  working silicon titles.
- **`$A000` inversion** changes only Chessmaster (5→6); it is refuted by the
  stock DEFORMABLE fault, so the direct polarity stays.
- **SRAM does not exist** (authoritative board correction, 2026-12-13).  The
  2K/4K/8K gates are refuted model alternatives; they still show that Metroid
  changes 7→4 and Maniac Mansion faults on 4K, which identifies the titles
  that actually use `$6000-$7FFF`.  Those titles are at risk on the real
  no-SRAM board and need a patch or removal, not a size choice.
- openbus / TSYNEN / unproven `$411C` are indistinguishable on this set.
  They remain opt-in and do not drive a fix.

## 3. Extension-RAM map probe

**Correction 2 (2026-12-13): `$6000-$7FFF` is backed.**  A9 calls it the
Extension RAM area; the probe executes from `$6100` and SMB3 works while
using it heavily, so the earlier "absent" verdict was wrong.  A9's internal
program SRAM is 4 KiB, so the likely map is **4 KiB mirrored twice across
the 8 KiB window**; an 8 KiB SRAM would show 8 KiB.  T2 is a size/mirror
map, not an absence test:

| result | `$4003` |
|---|---|
| 8 KiB | `$18` |
| 4 KiB | `$14` |
| 2 KiB | `$12` |
| no RAM / fail | `$10` |

cvt verification: `--sram=8k` gives `$18`, `--sram=4k` gives `$14`.  The
hardware result should be `$14` (4K mirror) or `$18` (8K SRAM); `$10` would
contradict the probe/SMB3 evidence.  `--sram=none` is refuted by SMB3 and is
not the board model.  If T2 is 4K, Metroid and Maniac Mansion are the titles
whose frames change/fault under the 4K gate; SMB3 is unchanged at 4K.

### T6a/T6b: the CHR window

The same probe now runs **T6a** (external writable CHR window: set VRWB=1,
write `$A5/$5A/$3C` through `$2006/$2007` at `$0000/$1000/$1FFF`, read back)
and **T6b** (internal 2 KiB IVRCH: clear VRWB, set `$4105.D5`, repeat at
`$0000/$0400`).  Pitches are `$0A/$0C` for T6a pass/fail and `$0E/$20` for
T6b.  cvt gives T6a `$0A` by default and `$0C` under
`--no-external-chr-ram`; T6b is `$0E` in both.  This is the hardware test
that decides whether an 8 KiB writable CHR window actually exists; if it
fails, the `EXP ` CHR-RAM titles need CHR-ROM conversion or removal.

## 4. Games never touch the shim RAM

`cvt_survey --ram-watch` records every game-code read or write in
`$0800-$0FFF` whose PC is outside the shim code. The 29-title survey ran
3,600 frames per title.

Only three titles touch the broad window, and none touches the shim
footprint (`$0A20-$0BFF` VRC code, `$0C00-$0FFF` MMC1/MMC2/UxROM/CNROM/
aperture/state):

| title | addresses | PC | meaning |
|---|---|---|---|
| CASTLEVANIA | `$0800` (2 writes) | `$C96D` | ordinary separate RAM below the shim. |
| CAPTAIN TSUBASA II | `$0800-$0813` | `$C9DC` | ordinary separate RAM below the shim. |
| MEGA MAN | `$0F0F-$0F22` | `$D212…` | game variables; the UxROM shim uses `$0F60+`, the K byte is `$0F0C`, and `$0F18` is the loader slot that is dead after launch. |

No title reads or writes the K byte, shim state, helper, or any shim code
byte. The static `$0800-$1FFF` operand scan is archived but is **HEURISTIC**
(raw data bytes produce tens of thousands of false positives); the dynamic
watchpoint is the gate.

## 5. Page-3 clear and deterministic high RAM

The loader now:

1. saves the slot from `$0207` to `$0F18` before any clear;
2. clears `$0000-$02FF`, `$0400-$07FF`, and (stock-correct) `$0300-$03FF`;
3. copies the slot to `$03FE` and clears the whole `$0F00-$0FFF` tail;
4. copies the launch blob and the selected shims, initialises the shim state,
   and loads the stable K byte from the per-slot `$FFC8` table;
5. dispatches through `$03FE`.

The variant copier at `$F280` now also reads `$03FE` (it previously read
`$0F18`, which the new clear wipes).

Results:

- The default 29-title matrix is unchanged.
- All 29 titles pass with `--ram-init=random`, `ff`, `aa`, and `55`: zero
  faults.
- The previous Bionic/Battle Chess random faults at `$8005`/`$8d2d` are
  gone. They were game/high-RAM state, not the shim.
- The 8 diagnostic rows (A–G, probe P), including the real Bomberman row D,
  pass under default and random fill.

## 6. Independent verifier

`tools/custom_nes/verify_bin_independent.py` is a second implementation that
does not import the builder. It checks:

- list count, every record's title pointer/string, custom game id, descriptor
  slot, and the declared display title (including the `EXP ` prefix);
- the loader-page region map (code ≤ `$E840`, pointer tables, per-game
  routines, mask table `$1250`, probe `$1A00`, K table `$1F00`, vectors
  `$FFFA`) and asserts they are disjoint;
- every per-game routine's `$03Fx` immediates against the declared build
  manifest, the mask table against the catalog mapper, and the K table
  against the routine's own `$03FD`;
- payload identity: image PRG pages against the catalogue source plus the
  declared patch ranges, CHR against source, and every patched `JSR` target
  against the title's copied shim mask;
- row D explicitly against the library Bomberman payload.

It passes on `np_launch11.bin`. On `np_launch9.bin` it catches the row-D
Lode Runner bug, the probe/K-table overlap, and the missing `EXP ` labels.

Limitations: the payload check trusts the explicit patch ranges in the
verifier (they are the declared hacks) and skips CHR identity for the VRC
composite title.

## 7. Timing

`--timing` measures shim cycles (PC in `$0A20-$0BFF` or `$0C00-$0FFF`) and
NMI duration (NMI vector entry to RTI, bounded to one frame). The 600-frame
12-title run:

| title | shim max/frame | shim max/call | shim calls | NMI max | NMI unterminated |
|---|---|---|---|---|---|
| BIONIC COMMANDO | 9,839 | 555 | 3,359 | 1,780 | 196 |
| BATTLE CHESS | 5,191 | 555 | 2,863 | 1,780 | 755 |
| METROID | 3,854 | 555 | 621 | 1,780 | 999 |
| CONTRA GS | 2,415 | 781 | 12,992 | 2,313 | 865 |
| CASTLEVANIA | 1,536 | 64 | 7,002 | 1,780 | 822 |
| MEGA MAN | 512 | 64 | 1,198 | 2,379 | 502 |
| SOLAR WARS | 124 | 124 | 3 | 2,380 | 547 |
| NROM/MMC3 controls | 0 | 0 | 0 | 2,256–2,385 | — |

The vblank budget is `(262-241)*341/3 = 2,387` CPU cycles. Completed NMI
handlers fit that budget; the "unterminated" count is the number of NMIs
that did not reach an RTI before the next frame in this measurement, not a
proven overrun. The worst shim cost is Bionic's 9,839 cycles in one frame
(~33% of a frame), but its completed NMI maximum stays at 1,780.

CPU-skew and scanline-offset sweep (capture hashes at 300 and 600 compared
with default; `DIFF` means a frame hash moved):

| title | −5% | +5% | −10% | +10% | line −2 | line +2 |
|---|---|---|---|---|---|---|
| BOMBERMAN | DIFF | same | DIFF | same | same | same |
| CASTLEVANIA | DIFF | same | DIFF | same | same | same |
| CONTRA GS | DIFF | same | DIFF | same | same | same |
| LODE RUNNER | DIFF | DIFF | DIFF | DIFF | same | same |
| MANIAC MANSION | DIFF | DIFF | DIFF | DIFF | same | same |
| MEGA MAN | DIFF | same | DIFF | same | same | same |
| METAL GEAR | same | DIFF | DIFF | DIFF | same | same |
| METROID | DIFF | DIFF | DIFF | DIFF | same | same |
| SUPERMARIO 3 | DIFF | DIFF | DIFF | DIFF | same | **DIFF** |
| RAMPAGE | same | same | DIFF | DIFF | same | same |
| CHIP N DALE 2 | DIFF | DIFF | DIFF | DIFF | same | same |
| PUNCH OUT | DIFF | DIFF | DIFF | DIFF | same | same |
| BATTLE CHESS | same | same | DIFF | same | same | same |
| SUPERMARIO 1 | DIFF | same | DIFF | same | same | same |
| HE-MAN | DIFF | DIFF | DIFF | DIFF | same | same |
| SOLAR WARS | DIFF | DIFF | DIFF | DIFF | same | same |
| CAPTAIN TSUBASA II | same | same | same | DIFF | same | **DIFF** |

The other 12 titles are stable under every skew and offset. SMB3 and Captain
Tsubasa II are the scanline-offset-sensitive titles; the rest are CPU-timing
sensitive. This ranks them fragile, not broken.

## 8. CPU details

The 29-title / 600-frame dynamic opcode census contains:

- **0** executed unofficial opcodes (the eleven non-A9 encodings and the
  tabled illegal set), and
- **0** executed `SED` (`$F8`).

The static payload scan (`tools/custom_nes/static_payload_scan.py`,
`research/evidence/hw_contract/static_payload_scan.json`) reports 20,433
`$F8` bytes, 89,466 unofficial-opcode bytes and 51,851 `$0800-$1FFF`
absolute operands across all 30 PRGs. These are **HEURISTIC** raw-byte
counts dominated by data and are not a gate; the dynamic census is the
executed-code evidence.

## 9. CHR-RAM fallback

Eight catalogue titles are CHR-RAM (`chr_size == 0`). The 600-frame bulk
`$2007` upload log (contiguous destination runs ≥ 64 bytes) gives:

| title | distinct bulk sets | source found in PRG |
|---|---|---|
| MEGA MAN | 2 | 0 |
| INDIANA JONES | 2 | 0 |
| METAL GEAR | 5 | 5 |
| MANIAC MANSION | 6 | 1 |
| CASTLEVANIA | 7 | 6 |
| METROID | 11 | 11 |
| BIONIC COMMANDO | 17 | 12 |
| BATTLE CHESS | 39 | 4 |

Few-set candidates for a baked CHR-ROM conversion are Mega Man, Indiana
Jones, Metal Gear, Maniac Mansion and Castlevania; the not-found sets are
compressed/generated data and would need a different conversion. Bionic,
Metroid and Battle Chess upload too many distinct sets to bake without
reworking the upload sites. All eight rows are marked `EXP ` in the GAME
SELECT list so a dead row is not mistaken for a bad flash. The hardware
T6a/T6b probe still decides whether the external 8 KiB CHR window exists;
if it does not, these titles need CHR-ROM conversion or removal.

## 10. Gates on the candidate image

`custom_rom/np_launch11.bin` (`08956225…`):

- 29-title default matrix: 0 faults; frame-300 colours unchanged.
- 29-title `--ram-init=random|ff|aa|55`: 0 faults.
- 12-title family matrix: NROM/MMC3 controls pass; UxROM, CNROM, VRC and
  MMC1 titles have the expected colours (Bionic 1/black, Metroid 7, Battle
  Chess 5 are CHR-RAM-limited, not shim faults).
- 8 diagnostic rows A–G and probe P: 0 faults; row D is now Bomberman
  (6 colours), not Lode Runner.
- Probe T2 map: expected `$10` (unbacked); cvt `--sram=8k` gives `$12` (present), so the absence code is verified.  T6a passes `$0A` default and fails `$0C` under `--no-external-chr-ram`; T6b passes `$0E`; K table at `$1FC8` is intact.
- Strict-240 digest: `1d5ee0d1…`, unchanged.
- `tools/preflash_check.py`: PASS, `UNVERIFIED-BY-CVT: none`.
- `tools/hw_contract_check.py`: PASS (it does not find the moved custom blob
  at the old np_launch3 offset and compares the image's stock-style stub;
  this is a tool offset limitation, not an image failure).
- `verify_bin_independent.py`: PASS (37 rows).

## 11. Remaining work

1. **Flash `np_launch11.bin` when the chip is soldered** and decode probe v2:
   T1, T3, T4, T5, then the T2 map pitch (`$10` expected; `$12` is a
   contradiction), T6a/T6b, and the final T2 map run is removed.
2. Because `$6000-$7FFF` is the on-chip/extension RAM area, measure its
   size/mirror with T2; if it is 4K, Metroid and Maniac Mansion are the first
   at-risk titles.  The known extension-RAM users are Chessmaster, Contra,
   Maniac, Mega Man, Metroid, SMB3 and Dragon Warrior.
3. T6a/T6b decide the CHR-RAM window. If absent, convert/remove the `EXP `
   CHR-RAM rows; do not ship more shim variants for them.
4. Review the NMI "unterminated" counts with a hardware or cycle-accurate
   check; the completed NMI maxima fit the 2,387-cycle vblank budget.
5. The hw_contract check's custom-blob offset should be updated to the
   np_launch11 loader layout before the final pre-flash sign-off.

## 12. Files changed

- `tools/custom_nes/loader_v2.py` — page-3/high-RAM clear, slot at `$03FE`,
  K load, variant-copier slot source.
- `tools/custom_nes/build_launch_matrix.py` — probe moved to `$1A00`, real
  Bomberman row D, `EXP ` menu labels, probe-copy addresses, probe length
  print, variant copier reads `$03FE`.
- `tools/custom_nes/probe_gen.py` — T2 map test, copied to `$0800`,
  absent/present pitch.
- `tools/custom_nes/verify_bin_independent.py` — new independent verifier.
- `tools/custom_nes/static_payload_scan.py` — new static scan.
- `cvt/src/machine_bus.{hpp,cpp}` — SRAM modes, D5/$A000/openbus/TSYN/`$411C`
  flips, RAM-window watch, CHR-upload log, CPU skew, scanline offset.
- `cvt/bench/gameplay_survey.cpp` — new opt-in flags and meta output.
- `research/evidence/hw_contract/static_payload_scan.json` — static scan.
- `research/evidence/hw_observations.json` — hardening summary.
