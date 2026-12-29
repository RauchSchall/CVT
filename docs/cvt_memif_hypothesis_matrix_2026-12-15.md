# CVT upper-RAM hypothesis matrix (WP2, 2026-12-15)

Scope: WP2 parametric upper-RAM decode variants (`V0/V-nes/V-1k/V-open/
V-partial/page0f-alias`) and their predictions against the calibration
corpus. Variants are gate/oracle models only; the default remains unchanged.
JSON: `research/evidence/memif_hypothesis_matrix_2026-12-15.json`.

## Variants

| variant | model | datasheet / source |
|---|---|---|
| `full4k` (default) | 4 KiB distinct `$0000-$0FFF`; `$1000-$1FFF` open-bus read, no store | A9 p.2/p.4/p.15 4 KiB; `$1000-$2000 Mapping` ambiguous, T1-pass inference open bus |
| `full4k-mirror1000` | `full4k` plus `$1000-$1FFF` mirrors `$0000-$0FFF` | prompt orientation V0 alternative; A9 p.15 wording |
| `mirror2k` (V-nes) | `$0800-$0FFF` mirrors `$0000-$07FF` (A11 ignored) | NES-style 2 KiB mirror hypothesis |
| `mirror1k` (V-1k) | `$0400-$0FFF` mirrors `$0000-$03FF` (A10/A11 ignored) | 1 KiB mirror hypothesis |
| `open-upper-bus/zero/ff` (V-open) | `$0800-$0FFF` writes lost; reads return open-bus latch / `0x00` / `0xFF` | open/floating upper RAM hypothesis |
| `stock-pages-only` (V-partial) | only pages `$08,$09,$0A,$0E,$0F` real; `$0B-$0D` open bus writes lost | WP0: stock touches only those upper pages |
| `stuck-bit0-upper` (V-open) | data bit 0 stuck at 0 in `$0800-$0FFF` | stuck data-bit hypothesis |
| `page0f-alias07` | `$0F00-$0FFF` aliases `$0700-$07FF`; rest distinct | page-`$0F` alias hypothesis (prior candidate) |

## Results (CVT-MEASURED against HW-OBSERVED / IMAGE-PROVEN)

| variant | T1 probe (HW PASS) | stock 240 digest (`1d5ee0d1…`) | np9 HW-good NROM/MMC3 (11 rows) | d79 all-Alien (record 9 Contra) | 1dd2 all-Alien (latest HW obs) |
|---|---|---|---|---|---|
| `full4k` | **PASS** | **PASS** (240/240, moved 0) | **11/11** | slot9 (not Alien) | slot9 (not Alien) |
| `full4k-mirror1000` | FAIL | witness 12/12 (eliminated by T1) | 11/11 | slot9 | slot9 |
| `mirror2k` | FAIL | witness 12/12 (eliminated by T1) | 11/11 | **all-Alien slot0** | **all-Alien slot0** |
| `mirror1k` | UNREACHED (menu fault) | witness 0/12 | 0/11 | fail | fail |
| `open-upper-bus` | probe not run | witness 12/12 (eliminated by T1) | 11/11 | all-Alien slot0 | fail |
| `open-upper-zero` | probe not run | witness 12/12 (eliminated by T1) | 11/11 | all-Alien slot0 | fail |
| `open-upper-ff` | probe not run | witness 12/12 (eliminated by T1) | 11/11 | fail | fail |
| `stock-pages-only` | **PASS** | **PASS** (240/240, moved 0) | **11/11** | slot9 (not Alien) | slot9 (not Alien) |
| `stuck-bit0-upper` | probe not run | witness 12/12 (eliminated by T1) | 11/11 | slot8 | fail |
| `page0f-alias07` | **PASS** | **PASS** (240/240, moved 0) | **11/11** | **all-Alien slot0** | slot9 (not Alien) |

Additional checks:

- np9 shim-copy rows (7 HW-failing rows: Battle Chess, Bionic Commando,
  Castlevania, Contra GS, Mega Man, Metroid, Solar Wars) are **not a clean
  RAM-decode discriminator**: the image itself has the documented UxROM/
  MMC1/CNROM/VRC translation bugs. Under `full4k` CVT still reaches all 7
  rows' own reset (`launch-ok`), because the shim bug changes bank content,
  not necessarily a CPU fault; under `mirror2k` 5/7 fault, `open-*` 5-7/7
  fault, `page0f-alias07` 2/7 fault. Hardware symptoms (black/garbled) are
  tracked as the image-side shim bugs, not used to eliminate `full4k`.
- `full4k`, `stock-pages-only`, `page0f-alias07` were the only variants with
  T1 PASS; all three ran the full strict 240 capture digest bit-exactly with
  0 moved titles. Other variants were eliminated by T1 before full stock
  digest; their stock witness (12 titles at 600 frames) is recorded in JSON.
- `T1` is the np_launch9 P1 probe decode. Its pass/fail tones in that old
  build shared a period and were decoded by amplitude
  (`docs/np_launch9_hardware_findings_2026-12-12.md` §2); the prompt records
  T1 pass, but this measurement caveat matters for `mirror2k`.

## Survivors and the new `1dd2` observation

Against the prompt §4 corpus (without the later `1dd2cd8b` flash result),
`page0f-alias07` is the only variant consistent with T1 PASS, stock digest,
np9 HW-good rows, and d79 all-Alien. `full4k` and `stock-pages-only` are
in stock/T1/np9-good but predict slot 9 for d79, contradicting the
HW-OBSERVED all-Alien result. `mirror2k` reproduces d79, but contradicts the
reported T1 pass.

The latest hardware observation (`1dd2cd8b`, all rows Alien, recorded in
`research/evidence/hw_observations.json`) was then added to the matrix.
`page0f-alias07` predicts slot 9 for its `$08CE` slot path (its alias only
touches `$0Fxx`), so **no upper-RAM variant survives the complete current
observation set**. This is a real result, not a failure to pick:

- `mirror2k` explains both d79 and 1dd2 all-Alien but contradicts the
  amplitude-only T1 pass.
- `page0f-alias07` explains T1 + d79 + stock but not 1dd2.
- `full4k`/`stock-pages-only` explain T1 + stock + np9-good but neither
  all-Alien failure.
- If the old T1 decode was wrong, `mirror2k` becomes the leading survivor;
  if T1 truly passed, the 1dd2 failure needs a different cause (or an
  address-specific decode not in this page-level lattice).

## Cheapest discriminating observation (do not flash until requested)

Use the v2 distinct-pitch P1 probe (already in `np_launch11`) or a one-row
RAM alias test that does **not** rely on the slot flow:

1. write/read `$0000`, `$0800`, `$0FFF`, `$08CE`, `$0F18`, `$0700` in
   order with intervening reads (so open-bus would not masquerade as stored
   data);
2. compare `$08CE` against `$00CE/$00CE+$0800` and `$0F18` against `$0718`;
3. report by distinct-pitch tones or on-screen pass/fail.

This single row distinguishes `mirror2k` (aliases `$08CE=$00CE`,
`$0F18=$0718`), `page0f-alias07` (`$0F18=$0718`, `$08CE` distinct), and
`full4k` (all distinct). It must not rely on `$03FE` or the menu descriptor
slot flow.
