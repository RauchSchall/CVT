# Addendum 3 pre-registered predictions (2026-12-16, before any further flash)

This file is a new pre-registration written after the 95197d62 result and
before any further hardware flash.  It does not edit
`docs/cvt_memif_predictions_2026-12-16.md` (the Addendum 2 pre-registration).
Labels: **CVT-MEASURED**, **HW-OBSERVED** (past), **UNTESTED** (these two
candidates are not flashed).

## A. Fixed diagnostic candidate `np_launch12.bin`

SHA-256 `9b43e3d554db485d2211cc98cdf591322d754623734e7ddfd1d530169085ba8b`
(`--beacons`, not flashed).  B1/B2 are at `$FF20`; P1/P2 probe blobs end
<= `$1F18`; P2 diagnostic shims are in low RAM `$0400-$05F1` and disjoint
from B3/T1b sentinels.

For a nonzero-slot row (e.g. P1 record 29/slot 35), predicted count-coded
loader pattern on hardware **if the beep-order fix is sufficient**:

- B1 = 2 tones; B2 = 2 tones; stage beacons audible.
- B3 = 9 count-coded groups (baseline + pages `$08..$0F`), each at
  `$4002=$38`; every group is 1 tone = pass, 2 tones = fail, all at full
  constant volume `$4000=$BF` (short gap `$18` inner tones, long gap `$38`
  after a group).  Under static `mirror2k` (conservative gate) the expected
  group counts are baseline/pass: 1, pages: `$08` 2, `$09` 2, `$0A` 2,
  `$0B` 1, `$0C` 2, `$0D` 2, `$0E` 2, `$0F` 2; under distinct 4 KiB upper
  RAM all nine groups are 1 tone.  The 95197d62 baseline only heard one tone
  due the old beep/volume encoding; this run tests the fix.
- B4 = 2 count-coded groups at `$4002=$2C`, each 1 tone = checksum match,
  2 tones = mismatch; expected 1 tone/1 tone given 95197d62 P1 T3/T4 PASS.
- P1: T1 first-fail code expected **2** under static mirror2k (the `$0800`
  write aliases `$0000`, so the first `$0000` readback fails), or **1** only
  if 4 KiB is distinct and the `$1000-$1FFF` checks do not alias; T2 class 4
  followed by size code 1 (8K); T1b expected **2** (FAIL) under mirror2k
  (context-mirror2k was falsified); T6a/T6b expected **2** (FAIL, cvt's
  unvalidated model contradicted by 95197d62; cvt predicts PASS); T3/T4
  expected **1** (PASS); T5 expected first-failing-case code **9** (case 8)
  in cvt and hardware; finished marker OK.
- P2: expected TW2/TS/TM1/TV1/TC all code **1** (PASS) in both full4k and
  mirror2k if the low P2 template is copied cleanly and B3 no longer
  overwrites it; a mismatch in any test is a hardware shim/mapper result,
  not a RAM alias result.
- Game rows: NROM/MMC3/Solar Wars remain identical to 95197d62 except the
  changed shim placements; expected same working set.  Metal Gear moved to
  ext SRAM `$6200`; Bionic/Metroid remain in low RAM and are **known
  yet-untested** failure candidates (random-input proof failed in cvt).

## B. Release candidate `np_release_proven.bin`

SHA-256 `e5e5280effb257a265ccb6990117d02f2e7f66adc33ee31edf140bb2b01699a2`
(no beacons, no probe rows; menu rows: ALIEN 3, BATMAN, BOMBERMAN, SOLAR
WARS, SUPER MARIO 1, SUPER MARIO 3).  Predicted hardware behavior if
flashed: custom boot/menu alive; all six rows launch their own titles and
run the NROM/MMC3 no-shim paths as on 95197d62.  SOLAR WARS uses the same
CNROM shim relocated from low RAM to ext SRAM `$6200` (new placement:
**UNTESTED**; risk is an ext-SRAM copy/execution or clear issue, not RAM
alias).  No unproven rows or diagnostic beeps are exposed.

## C. Gate acceptance (offline, CVT-MEASURED)

Both candidates must keep: stock 240/240 with digest
`1d5ee0d12a06573f71ea4f32ef7fc2270588d3923fbaf9c9a8a5383519bb48c3` on
full4k/default (and unchanged under mirror2k per the gate model), 29/29
library rows 0 faults under full4k and mirror2k, launch identity and slot
alias gates under both, independent verifier PASS, and diagnostic
disjointness assertions PASS.  Do not flash unless requested.
