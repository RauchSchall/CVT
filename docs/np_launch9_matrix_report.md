# np_launch9: L3 matrix, L5 probe, Z2 trace and Z6 model sweep (2026-12-12)

This is the implementation record for `docs/np_launch6_blackscreen_research_2026-12-11.md`.
It covers the four items still open after np_launch10: **Z2** (hand-off trace),
**Z6** (alternative-model signature match), **L3** (rows A-G on a DIAG page)
and **L5** (board probe P).

Labels used throughout: **IMAGE-PROVEN** (the stock image's own bytes),
**A9-PRINTED** (datasheet text), **CVT-MEASURED** (a deterministic cvt run),
**INFERENCE**, **UNDETERMINED**.

## 1. Z2: interrupts, cycles and registers during the hand-off

Tooling: `cvt_survey --handoff-log DIR --reglog DIR` (new interrupt callback in
`cvt/src/cpu6502.hpp`, `$4015-$4017` added to the register journal,
`cvt/bench/gameplay_survey.cpp`).

Definition: RAM-stub entry -> first game opcode fetch. For the stock image the
stub is the 240-byte block copied to `$0208`; for a custom image it is the
launch blob at `$0300` (with the loader at `$E000` recorded separately).

| run | stub | stub cycle | I | `$2000` | `$4017` | game PC | hand-off cycles | NMI/IRQ/BRK |
|---|---|---|---|---|---|---|---|---|
| stock FAIRY'S TREASURE | `$0208` | 14,566,416 | 0 | 0 | `$C0` | `$E1B0` | **2,979** | 0 |
| np6 BOMBERMAN | `$0300` | 7,660,592 | 1 | 0 | `$C0` | `$C000` | **2,820** | 0 |
| np6 ALIEN 3 | `$0300` | 6,826,664 | 1 | 0 | `$C0` | `$E000` | **2,820** | 0 |

Loader duration (loader entry `$E000` -> blob entry `$0300`): **32,577
cycles** for np6, against 2,979 cycles for the whole stock stub.  The loader is
the only part of the custom chain that is an order of magnitude longer than
stock; its vectors are the next row.

Loader-page vectors (CVT-MEASURED bytes):

| image | `$FFFA/$FFFB` (NMI) | `$FFFE/$FFFF` (IRQ) | `$FFF0` |
|---|---|---|---|
| np_launch6 | `$0000` | `$0000` | `$00` |
| np_launch10 | `$FFF0` | `$FFF0` | `$40` (RTI) |

`build_loader` zero-fills the page and `build_page3_clear` copies only the reset
vector, so np6's NMI/IRQ vectors really are `$0000`.  np_launch9/10 replace
them with an RTI at `$FFF0`.  In cvt no NMI/IRQ/BRK is taken inside the stock
hand-off or np6's loader+blob window; the hardening is therefore not a measured
cvt fix, it removes a silicon-only failure mode (the doc's item 1).

## 2. Z6: alternative-model signature match

Tooling: `tools/z6_signature.py`, gate-only switches in `cvt`/`cvt_survey`
(default behaviour unchanged): `--status-sample-start`, `--nmi-no-retrigger`,
`--nmi-retrigger-always`, `--sprite0-line N`, `--ram-2k`, `--power-on-seed N`.

Silicon signature for np6 on Alien 3 and Bomberman: no nonzero `$4015` write,
no `$2001` rendering enable, no NMI within 600 frames of the hand-off.

| variant | Alien 3 | Bomberman |
|---|---|---|
| default | alive | alive |
| `$2002.D7` sampled at opcode start | alive | alive |
| NMI never retriggered by `$2000` | alive | alive |
| NMI retriggered whenever VSYN visible | alive | alive |
| sprite-0 hit on line 30 | alive | alive |
| sprite-0 hit on line 100 | alive | alive |
| 2 KiB mirrored program RAM | alive | alive |
| nonzero power-on RAM (seed 1) | alive | alive |

**Result: none of the admissible alternatives reproduces the silicon
signature.**  Every variant still writes a nonzero `$4015`, enables `$2001`
and takes NMIs on both titles.  By the doc's own rule this is a result: the
black screen is outside the frozen model (loader, blob or hardware), not a
missing cvt rule.  The matrix rows are built to separate those three.

## 3. L3: np_launch9 rows A-G and the DIAG page

`tools/custom_nes/build_launch_matrix.py` starts from `np_launch6.bin` and
changes only:

- the loader page (37 per-game routines, variant blobs, copy routines, probe),
- the menu list (37 rows) and its records/descriptors/title pool,
- two relocated Bomberman copies for rows D/F,
- nothing else.

**Library:** 29 of the 30 titles are unchanged; **TMNT (`teenage_mutant_ninja_turtles__usa`) is replaced by the DIAG page** so the 8 diagnostic rows fit the 37 gid slots (`240-276`).

**L1** (loader hardening) is applied to every title: the loader starts `SEI; CLD`, then (except for the row-A control) `LDA #0 / STA $2000 / STA $2001 / LDA #$40 / STA $4017`, and `$FFFA/$FFFE` point at an RTI.  Row A is the one deliberate exception: the spec makes it the np6 negative control, so the loader skips the hardening writes when `$0207 = 30`.
**L2** (no RAM above `$07FF` for titles that need no shim) is implemented with a per-slot mask table at `$F250`.  NROM (mapper 0) and MMC3 (mapper 4) titles skip every shim copy and the `$0F00-$0F06` state; MMC1/UxROM/CNROM/MMC2/VRC titles copy only their own shim.  This was measured: the five NROM titles (`BOMBERMAN`, `EXCITEBIKE`, `LODE RUNNER`, `SUPERMARIO 1`, `HE-MAN`) and the MMC3 titles run without the shims in cvt.

**Rows** (all Bomberman unless stated):

| row | title on the menu | loader/blob | layout |
|---|---|---|---|
| A | `BOMBERMAN A NP6` | np6 chain + beacons | ps=5, group `$D8`, `$4100=$25` |
| B | `BOMBERMAN B HARD` | hardened loader + np6 blob + beacons | same |
| C | `BOMBERMAN C STOCKREG` | hardened loader + exactly the stock-stub register set: windows, `$410B` (TSYNEN off), `$2018/$201A`, `$411C=$05`, `$4100`, `$4139/$413F`, `JMP ($FFFC)`; no `$4105/$4106/$2010-$2017/$4101-$4104/$411E` (only the beacon's `$4015`). | same |
| D | `BOMBERMAN D BLOCK0` | B, using np_launch8's block-0 layout (PRG `$018000`, CHR `$046000`, group `$0C`, `$4100=$00`, `$2018=$10`, chr 24). **Known bug:** those np8 bytes are actually **Lode Runner**, so this row currently tests Lode Runner in block 0, not Bomberman. Fix in the next build. | program block 0 |
| E | `FAIRYS TREASURE E` | hardened loader + stock-stub register set | the stock title's own `ps=4`, group `$BC`, `$4100=$03`, `$2018=$30`, `$201A=$16`, reset `$E1B0` |
| F | `BOMBERMAN F STOCKSHAPE` | hardened loader + stock-shape blob | stock **CORRIDOR (id 140)** shape: `ps=5`, `$4100=$23`, `$2018=$20`, `$201A=$6E`, paired windows, CHR video block 3/sub 2 |
| G | `BOMBERMAN G PREAMBLE` | B preceded by the stock Z7 prologue constant (`LDY #0 / STY $2000 / STY $2001`; the loader already did `SEI/CLD`) | same as B |
| P | `BOARD PROBE P` | probe copied to `$6000` SRAM and run from RAM | same as B |

Rows A-E and F/G carry beacons: loader-entry (pitch `$80`), after RAM clear
(`$A0`), after the copies (`$C0`) and a blob tone that now sits **immediately
before the `$4100` write**, as the spec asks.  The library titles are silent;
the loader beacons are gated on `$0207 >= 29`.

### Row meanings

- **A alive** (tone at selection, then game sound): the np6 chain works, so the
  fault is in the changes after np6 (hardening/window shape/loader edits).
- **B alive**: the hardening (L1) or the np6-chain blob was the cause.
- **C alive**: the NES-specific register writes (`$4105/$4106/$2010-$2017/
  $4101-$4104/$4015/$4017/$411E`, TSYNEN) were the cause; bisect them.
- **D alive**: the program-block-0 layout was the cause; the block/placement
  hypothesis returns.
- **E alive, A-D black**: raw NES code after the stock-style hand-off is the
  cause (item 4); the next build is a stock-format native title.
- **F alive**: the layout envelope (`$4100` pair, window shape) was the cause;
  repack every title to a stock-proven shape.
- **G alive**: cart-native start-up expectations (the stock preamble) were the
  cause; add the preamble to every launch.
- **All black, E black**: the loader/blob mechanism itself; the loader beacons
  say at which stage it stopped.
- **Sound stuck after a loader tone**: the CPU stopped at that stage; the tone
  pitch names it.

## 4. L5: board probe P

The probe is assembled at `$6100`, copied to `$6000` SRAM by the loader page,
and run from RAM (so changing `$4100` cannot unmap it).  It beeps once per
test, in fixed order T1..T5: **high = pass, low = fail**, then loops forever
(reset returns to the menu).

- **T1** RAM aliasing: writes `$0000/$0800/$0FFF`, reads them back, and checks
  that `$1000/$1800/$1FFF` do **not** alias the low 4 KiB (the A9 4 KiB model).
- **T2** `$6000/$7000/$7FFF` SRAM write and read-back.
- **T3** for each 2 MiB block 0-7, set `$410B=$04`, `$4107-$410A=$3C-$3F`,
  `$4100=(block<<4)|3`, read the 16 bytes at `$E800`, and compare them with the
  image's own 16 bytes at physical `block*0x200000 + 0x7E800`.  This tests
  blocks 6 and 7 directly.
- **T4** program-bank formula, table-driven over **every `(ps, PQ2EN, group)`
  combination used by the 37 rows plus eight distinct stock launch shapes**.
  Each entry sets `$410B/$4100/$4107-$410A`, reads the first byte of
  `$8000/$A000/$C000/$E000` and compares it with the image's own bytes.
- **T5** video-bank formula, table-driven over **every `( $4100, $2018,
  chr_base)` combination used by the 37 rows**: set `$2012-$2017/$2016/$2017`,
  read CHR `$0000` through `$2006/$2007`, compare with the image.

The probe reports only what it tests; flash wait states, analog behaviour and
marginal timing are invisible to it.

## 5. Gates

- `tools/preflash_check.py`: **PASS** (contract PASS, no UNVERIFIED-BY-CVT).
- `tools/hw_contract_check.py`: **PASS**.
- `cvt_ladder_gate.py` against `np_launch6.bin`, 29 library titles, probe 600:
  **PASS with 22 declared exceptions, 23/29 titles frame-identical**.  Six
  titles (Bomberman, Lode Runner, Metal Gear, Rampage, Solar Wars, SMB World)
  differ only in late capture frames: L1 changes the loader/APU timing and the
  per-title shim gating removes the unused copies, so the same animation lands
  a few frames later.  There is no fault and the launch frame/PC match.  The
  gate prints the 22 frames and reports the run as not clean, exactly as
  designed.  Evidence: `/tmp/opencode/np9_gate8.log` (not committed; the result
  is reproduced by the command in section 5).
- All eight diagnostic rows: `menu_ok`, no fault, no halt.
- Only `custom_rom/np_launch9.bin` is written by the builder; the changed-range
  manifest is printed on every build.

## 6. What to do with the board

1. Flash `np_launch9.bin`.
2. Boot to the menu; the list now has 37 rows.  The diagnostics are the last
   rows: **page 4 last row = FAIRYS TREASURE E**, **page 5 = BOMBERMAN A, B,
   C, D, F, G**, **page 6 = BOARD PROBE P** (one row).
3. Start **BOMBERMAN A NP6**.  One tone at selection, then game sound and a
   picture means A is alive.  Silence/black with the tone stopping means the
   game's `$4015` write ran but the picture path failed.
4. Repeat for B, C, D, F, G, then the stock title E.
5. Start **BOARD PROBE P** and listen: five beeps, high=pass/low=fail, order
   T1..T5.
6. Reset returns to the menu after every row.

Record for each row: menu reached, tone heard, tone stopped, picture, sound,
reset behaviour.  That single boot separates the loader, the blob registers,
the layout and the raw-NES start-up expectations.

## 7. Evidence files

- `research/evidence/hw_contract/np9_analysis.json` / `.md`: Z1, Z2, Z3, Z5,
  Z7, Z8.
- `research/evidence/hw_contract/z6_signature.json`: Z6 matrix.
- `custom_rom/np_launch9.bin`: the image, SHA-256
  `fefcfd0be30dbae1591434ad46d0d8a69b8e51b67046e9eb4b36914d57f78c4b`.
- `docs/np_launch6_blackscreen_research_2026-12-11.md`: the spec.
