# np_launch9 hardware findings and UxROM root cause (2026-12-12)

This is the consolidated record of the np_launch9 hardware session and the
follow-up cvt analysis. Labels: **HW-OBSERVED** (user saw/heard it on the
board), **CVT-MEASURED** (deterministic cvt run), **INFERENCE**, **UNKNOWN**.

Image on the chip during the session:
`fefcfd0be30dbae1591434ad46d0d8a69b8e51b67046e9eb4b36914d57f78c4b`
(29 library titles + 8 DIAG rows). The chip was subsequently unsoldered, so
the results below are the complete hardware record for this image.

## 1. Hardware result matrix

Rows are the 1-based menu positions of np_launch9.

| # | title | mapper | shim | hardware result | label |
|---|---|---|---|---|---|
| 1 | ALIEN 3 | 4 MMC3 | skipped | works | HW-OBSERVED |
| 2 | BATMAN | 4 MMC3 | skipped | works | HW-OBSERVED |
| 3 | BATTLE CHESS | 1 MMC1 | copied | black | HW-OBSERVED |
| 4 | BIONIC COMMANDO | 1 MMC1 | copied | black | HW-OBSERVED |
| 5 | BOMBERMAN | 0 NROM | skipped | works | HW-OBSERVED |
| 7 | CASTLEVANIA | 2 UxROM | copied | **boots, garbled tiles, no sound** | HW-OBSERVED |
| 10 | CONTRA GS | 23 VRC | copied | black | HW-OBSERVED |
| 17 | MEGA MAN | 2 UxROM | copied | black | HW-OBSERVED |
| 19 | METROID | 1 MMC1 | copied | black | HW-OBSERVED |
| 26 | SOLAR WARS | 3 CNROM | copied | black | HW-OBSERVED |
| 27 | SUPERMARIO 1 | 0 NROM | skipped | works | HW-OBSERVED |
| 28 | SUPERMARIO 3 | 4 MMC3 | skipped | works | HW-OBSERVED |
| 30 | BOMBERMAN A NP6 | 0 NROM | skipped | works | HW-OBSERVED |
| 31 | BOMBERMAN B HARD | 0 NROM | skipped | works | HW-OBSERVED |
| 32 | BOMBERMAN F STOCKSHAPE | 0 NROM | skipped | works | HW-OBSERVED |
| 33 | BOMBERMAN G PREAMBLE | 0 NROM | skipped | works | HW-OBSERVED |
| 34 | BOARD PROBE P | 0 NROM | skipped | five beeps; see §2 | HW-OBSERVED |
| 35 | BOMBERMAN C STOCKREG | 0 NROM | skipped | works | HW-OBSERVED |
| 36 | BOMBERMAN D BLOCK0 | 0 NROM | skipped | works, **but the ROM is Lode Runner** | HW-OBSERVED / builder bug |
| 37 | FAIRYS TREASURE E | stock | skipped | crashes back to the menu | HW-OBSERVED |

Untested library rows: 6, 8, 9, 11–16, 18, 20–25, 29.

### What the matrix proves

1. **NROM and MMC3 work.** Mario 1, Bomberman, Alien 3, Batman and SMB3 all
   run. The loader, menu, NES register hand-off and the no-shim path are
   proven on silicon.
2. **Every shim-needing mapper fails**, with UxROM partially booting
   (Castlevania garbled, Mega Man black).
3. **The original np6 chain is not the cause.** Row A (np6 blob, no
   hardening, no shims for Bomberman) works. The working rows share one
   property: they skip the shim copies.
4. **Row D is invalid as a Bomberman block-0 test.** The bytes at
   `np_launch8`'s `0x018000`/`0x046000` are **Lode Runner**, not Bomberman.
   Lode Runner in block 0 working is still a useful datum, but real Bomberman
   in block 0 remains untested.

## 2. Title 34 probe audio decode

Source: `research/Debug_np_launch9.wav` (44.1 kHz float, 1.79 s).

The recording contains five probe beeps, about 0.184 s each, from 0.59 s to
1.51 s. The probe’s pass beep uses `$4000=$BF` (constant volume 15); the fail
beep uses `$4000=$20` (constant volume 0). They share the same period, so the
only difference is volume.

| beep | window | RMS | relative | decode |
|---|---|---|---|---|
| T1 | 0.59–0.77 s | 0.0060 | loud | **pass** |
| T2 | 0.77–0.95 s | 0.0008 | ~13 % | **fail** |
| T3 | 0.95–1.13 s | 0.0008 | ~13 % | **fail** |
| T4 | 1.13–1.31 s | 0.0069 | loud | **pass** |
| T5 | 1.31–1.49 s | 0.0065 | loud | **pass** |

**Most likely probe result: T1 pass, T2 fail, T3 fail, T4 pass, T5 pass.**

> **Correction (2026-12-16, Addendum 3 — supersedes Addendum 2):** this v1
> probe used **volume-coded RMS amplitude** with one shared period. The
> phone/AAC path distorts amplitude and harmonics, so **T1, T2 and T3 are
> recorded as DECODE UNRELIABLE**, and the whole v1 probe is not valid
> evidence; T1 is NOT a strong alias test. The count-coded FFT probe run on
> 95197d62 gave T1 FAIL, T2 class 4 (8K) and T3 PASS, superseding this run.
> Addendum 2's statement that T1 PASS was strong is withdrawn.

Consequences:

- **T1/T2/T3**: historical volume-coded RMS values only, **DECODE
  UNRELIABLE**; do not use them for the memory model.  The count-coded
  95197d62 run supersedes them (T1 FAIL, T2 class4 8K, T3 PASS).
- **T4/T5**: also from the same unreliable volume-coded method; the
  count-coded 95197d62 run re-measured T4 PASS/T5 FAIL (first failing case
  index to be reported by the fixed probe).

The probe is not a game: the black screen is intentional, and “music off” is
the end of the five beeps. The pass/fail tones must be given distinct periods
in the next build.

## 3. UxROM root cause found in cvt

`cvt_survey --rom custom_rom/np_launch9.bin` on Castlevania (id 3) and Mega Man
(id 17), with `--reglog` and `--handoff-log`, shows:

### Loader launch state (Castlevania)

```
$4100 = $15        program block 1, video block 5
$4107 = $00        switchable window page 0
$4108 = $01
$4109 = $3E        hard-coded constant
$410A = $E0        group base
$410B = $82        ps=2 (16 pages = 128 KiB) + TSYNEN
$2018 = $01
```

The game is packed at program group `$E0` (`0x200000 + 0xE0*0x2000`), so its
pages are `$E0–$EF`.

### What the UxROM shim writes

The shim is at `$0F60`. Every game bank write reaches `shim2` and writes
`$4107 = A*2`, `$4108 = A*2+1`:

| game bank | shim writes | correct group-relative pages |
|---|---|---|
| 0 | `$00/$01` | `$E0/$E1` |
| 1 | `$02/$03` | `$E2/$E3` |
| 4 | `$08/$09` | `$E8/$E9` |
| 6 | `$0C/$0D` | `$EC/$ED` |

The shim never adds the group base. It also never writes `$4109/$410A`; the
loader leaves them at `$3E/$E0`, not at the game’s last bank.

### Why Castlevania and Mega Man behave differently

- **Castlevania** boots because its reset path starts in a window the loader
  happened to set well enough, but every switched bank points at page 0 of the
  block, not the game at `$E0`. That explains garbled tiles and no sound.
- **Mega Man** needs the last-bank window for its reset path; `$4109=$3E` /
  `$410A=$E0` do not describe a 128 KiB game at `$E0`, so it black-screens.

The same group-base omission must be audited in the MMC1, CNROM and VRC
shims; those are exactly the titles that fail on hardware.

## 4. Revised diagnosis

The failure is **shim translation of the VT18 window pages**, not the loader,
the blob, the internal-RAM location, or the menu:

1. The shims treat their mapper bank number as a page number starting at 0.
   The custom packer places every game at a non-zero group base, so the shim
   must add that base.
2. The loader hard-codes `$4109=$3E` and sets `$410A=group`; the fixed
   `$C000/$E000` windows must come from the game’s placement and size (last
   bank), not a constant.
3. NROM/MMC3 titles skip the shims and work; every shim-needing title fails.

The old T1 decode is unreliable and does not rule anything out; 95197d62
T2 class 4/8K now establishes that external SRAM `$6000-$7FFF` is real
8 KiB RAM.  The MMC1/VRC hardware failures remain a shim/mapper path issue
to be discriminated by a probe, not a RAM-alias inference.

## 5. Fix plan (no hardware required)

1. **UxROM shim**: add the per-title group base (`$03F1`) to the `A*2` page.
2. **Loader windows**: derive `$4107–$410A` from the placement and the game
   size instead of `$4109=$3E`; for UxROM the fixed `$C000/$E000` windows are
   the last 16 KiB bank.
3. **MMC1/CNROM/VRC**: audit each shim for the same missing base and for
   fixed-window assumptions; fix and gate in cvt.
4. **Row D**: replace the np8 Lode Runner bytes with real Bomberman PRG/CHR.
5. **Probe**: distinct pass/fail periods, audible volumes for the loader
   beacons, split T2 into `$6000/$7000/$7FFF`, and put the probe code/tables
   in internal RAM so a T2 failure cannot corrupt the test.
6. **Row E**: add an E2 variant (Fairy through the full hardened blob) to
   separate the stock hand-off crash from the shim bug.
7. Re-run the cvt gate, then flash one image when the chip is back.

## 6. Evidence

- `research/Debug_np_launch9.wav`: title-34 recording.
- `research/evidence/hw_contract/probe_audio_decode.md`: beep decode.
- `research/evidence/hw_contract/uxrom_cvt_finding.md`: UxROM trace.
- `docs/np_launch9_matrix_report.md`: image construction and gates.
- `research/evidence/hw_observations.json`: hardware corpus.
