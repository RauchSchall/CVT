# CVT memory-interface addendum matrix (2026-12-16)

Evidence labels: **HW-OBSERVED** (board/user; audio-decoded rows carry the
RMS caveat), **CVT-MEASURED** (deterministic cvt), **IMAGE-PROVEN**,
**UNTESTED**. Machine-readable data:
`research/evidence/memif_addendum_matrix_2026-12-16.json`.

**Addendum 3 correction (2026-12-16, supersedes Addendum 2 claims below):**
the np9 T1/T2/T3 probe used a volume-coded RMS decode and is
**DECODE-UNRELIABLE**; T1 PASS is NOT strong alias evidence and must not be
used to reject mirror2k.  The count-coded FFT 95197d62 run gave P1 T1 FAIL,
T2 class4 8K, T1b FAIL, T3/T4 PASS, and falsified `context-mirror2k` (it
predicted T1b PASS).  Static `mirror2k` is now the **conservative pre-flash
gate model** (INFERENCE, not a proven profile), used together with full4k.
The old table rows headed "np9 T1 PASS (HW, strong real alias test)" are kept
only as historical CVT predictions of that unreliable observation.  See
`docs/cvt_memif_addendum3_results_2026-12-16.md`.

The matrix was produced by running cvt for each variant, not by fitting a
profile by hand. Values come from
`research/evidence/memif_hypothesis_matrix_2026-12-15.json` and the held-out
addendum runs in `/tmp/opencode/addendum_7ef.json` /
`addendum_7ef_missing.json` (merged into the JSON above). `7ef60b17` rows are
**CVT-MEASURED predictions**, not hardware results: that image was not
flashed. `e6c58c13` is **UNTESTED** (chip overwritten by `1dd2cd8b`; no
gameplay result was recorded).

**Addendum 2 corrections (2026-12-16):** np9 T1 is a strong real alias test
(T1 is beep 1; its loud pass vs noise-level fail beeps was measured at ~7x
RMS, and any 1 KiB or 2 KiB mirror of the low 4 KiB fails it).  Page `$08` is
stock-proven (all 256 bytes written, 69 read; `1dd2cd8b` stored its slot and
parameters there), so the d79/1dd2 failures cannot be excused as untouched or
unproven upper RAM.  The np9 shim-row failures have an independent image-side
shim-translation cause and are not RAM-decode evidence.  np9's T2 and T3
failed on hardware and were never re-measured: they are recorded as **fail,
unresolved** in the table below (old probe; not the current P1 T2/T3 code).
The A9 p.10 `$4105&0x80` exchange note is under **Video Memory Bank Mapping**
(PPU pattern-table half swap), not CPU-RAM decode; see the corrected
`docs/cvt_memif_inventory_2026-12-15.md`.  Context-dependent decode is a new
hypothesis with stated register condition in
`docs/cvt_memif_predictions_2026-12-16.md`; it is not yet a finding.

`mirror1k` in `cvt` repeats the whole 4 KiB RAM modulo 1 KiB. It cannot boot
even the stock 240 image: the stock menu faults before launch (`unsupported
VT18 opcode $3 at CPU $7`, PCs `$FB84..$FB9F`). It is therefore recorded as a
degenerate alias model, not a survivable menu profile. The next-image
acceptance target is full4k and mirror2k (plus the low-footprint proof below).

## Matrix

| Observation | full4k | mirror2k | mirror1k | page0f_alias_07 | open-upper-bus | open-upper-zero | open-upper-ff | stock-pages-only | full4k-mirror1000 | stuck-bit0-upper |
|---|---|---|---|---|---|---|---|---|---|---|
| stock 240 digest `1d5ee0d1…` | exact PASS | exact PASS | 0/12 witness | exact PASS | exact PASS | exact PASS | exact PASS | exact PASS | 12/12 witness | 12/12 witness |
| np9 T1 PASS (HW, strong real alias test) | PASS | FAIL | NO_WAV | PASS | missing | missing | missing | PASS | FAIL | missing |
| np9 T2/T3 FAIL, unresolved (HW; never re-measured) | fail, unresolved | fail, unresolved | fail, unresolved | fail, unresolved | fail, unresolved | fail, unresolved | fail, unresolved | fail, unresolved | fail, unresolved | fail, unresolved |
| np9 NROM/MMC3 launch (11/11 HW) | 11/11 | 11/11 | 0/11 | 11/11 | 11/11 | 11/11 | 11/11 | 11/11 | 11/11 | 11/11 |
| np9 shim rows fail (HW image-side bug) | 7/7 cvt pass (0 faults) | 2/7 launch, 5 faults | 0/7 launch, 7 faults | 5/7 launch, 2 faults | 1/7 launch, 6 faults | 2/7 launch, 5 faults | 0/7 launch, 7 faults | 3/7 launch, 4 faults | 7/7 cvt pass | 5/7 launch, 2 faults |
| d79e78bf all-Alien (HW) | slot9 | all-Alien slot0 | fail | all-Alien slot0 | all-Alien slot0 | all-Alien slot0 | fail | slot9 | slot9 | slot8 |
| 1dd2cd8b all-Alien (HW held-out) | slot9 | all-Alien slot0 | fail | slot9 | fail | fail | fail | slot9 | slot9 | fail |
| `7ef60b17` predictions (CVT-MEASURED, not flashed) | 37/37, 0 faults, T1 PASS | 27/37, 10 faults, T1 FAIL | 0/37, 37 faults, T1 NO_WAV | 35/37, 0 faults, T1 PASS | 0/37, 37 faults, T1 missing | 0/37, 37 faults, T1 missing | 0/37, 37 faults, T1 missing | 27/37, 10 faults, T1 PASS | 35/37, 0 faults, T1 FAIL | 15/37, 11 faults, T1 missing |

The `np9 shim` row is HW-OBSERVED fail because of the known np9 image-side
shim-translation bug (the same titles fail in the hardware matrix); it is
recorded here but is not treated as an independent RAM-decode discriminator.
`7ef60b17` shim counts cover the eight shim library slots (including Tetris).
The np9 T2/T3 row is HW-OBSERVED fail with no later re-measurement: np9 T3
was a direct flash-read-through-the-console check (`$E800` signature through
`$4100`), so flash-read integrity at console speed remains **open, not
cleared**, until a later probe actually runs; the next diagnostic B4 beep
addresses that directly.  These old T2/T3 probes are not the current P1 T2
class/size or T3 code, so the CVT cells are not claims that the current
probes reproduce the old failure.

## What each variant fails

- **full4k (default):** fails `d79` and `1dd2` (predicts slot9, not all-Alien);
  predicts np9 shim rows pass whereas the hardware shim-translation bug fails
  them. It passes stock digest, T1, np9 NROM/MMC3 and the `7ef60b17` default
  prediction.
- **mirror2k:** fails the np9 **T1 PASS** (CVT FAIL). Addendum 2 treats that
  PASS as a strong real alias test, so static mirror2k is not a surviving
  board profile for both contexts; it remains a conservative alias/envelope
  gate model. The new **context-mirror2k** hypothesis (mirror2k only while the
  menu/loader register plate holds; full4k after the blob/probe plate) keeps
  T1 PASS in the post-plate context and is tested by the B3/B5 diagnostic
  predictions in `docs/cvt_memif_predictions_2026-12-16.md`; it is not yet a
  finding.
- **mirror1k:** fails stock boot/menu and therefore every row; all counts are
  0 (or NO_WAV). Stock 240 itself fails, so this is a rejected alias model.
- **page0f_alias_07:** fitted to d79; predicted d79 all-Alien and T1 PASS, but
  failed its first held-out prediction: `1dd2cd8b` does not touch page `$0F`
  and was predicted to launch slot9, while the board launched Alien 3 on every
  row. **FALSIFIED**; it is no longer a candidate-oracle profile.
- **open-upper-bus / open-upper-zero / open-upper-ff:** stock digest matches
  (open bus/zero/FF values do not move the stock digest), np9 NROM/MMC3 and
  most other rows can pass, but T1 is missing/unreliable and `1dd2` fails (and
  `open-upper-ff` also fails d79). They do not explain every row.
- **stock-pages-only:** T1 and stock pass; d79 and 1dd2 are predicted slot9
  (fail the hardware all-Alien rows), and only 3/7 np9 shim rows launch.
- **full4k-mirror1000:** T1 fails; d79/1dd2 are slot9 (fail hardware).
- **stuck-bit0-upper:** T1 missing; d79 slot8 and 1dd2 fail; shim rows partial.

## Conclusion: no variant explains every row

**No single upper-RAM decode profile is consistent with all six observation
rows.** That means at least one of:

1. the missing mechanism is outside the tested decode variants (for example a
   partial/flash-read or data-side failure), or
2. the np9 T1 hardware decode (audio RMS) is wrong, or
3. the cause is not upper-RAM decode at all.

Non-RAM explanations that fit the same rows, without fitting a profile:

- Every failing np11 image shares the new library records/descriptors/titles
  that np9 does not have. A **data-side** cause — descriptor byte 7 read as 0,
  record/descriptor placement, or a flash sector that reads differently at
  console speed than at the programmer's — fits `d79e78bf`, `1dd2cd8b`,
  `bed3a20c` and `dd40e286` equally well.
- `e6c58c13`, the only image isolating "np9 loader + new data", has **no
  gameplay result** (UNTESTED; overwritten by `1dd2cd8b`).
- The new loader's B1/B2 beacons (Task C) distinguish "slot lost in the
  clears" (B1=2, B2=1) from "slot was already 0 at entry / data-side or menu
  copy gives 0" (B1=1, B2=1) on the next diagnostic flash.
