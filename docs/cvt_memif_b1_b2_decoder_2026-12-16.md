# Loader B1–B4 beacons and B5 T1b decoder note (2026-12-16)

The diagnostic build (`build_launch_matrix.py --beacons`) emits loader
beacons on **all** rows, including P1/P2 (Addendum 2 Task A). The earlier
B1/B2-only note and the probe-slot skip are superseded.

## Tone identity (CVT-MEASURED constants)

All use APU pulse channel 0 (`$4000-$4003`, `$4015`). `$4003=0`; pitch is
the `$4002` low byte (f ≈ 1,789,772.5 / (16·(low+1))). **Loud = `$4000=$BF`
(constant volume 15); silent/fail = `$4000=$20` (volume 0).**

| beacon | when | control / pitch | encoding |
|---|---|---|---|
| B1 | immediately after `LDA $0207 / STA $03FE`, before any clear | `$4002=$5C` (~1203 Hz) | 1 tone if saved slot == 0, 2 tones if nonzero |
| B2 | after all clears/copies, before dispatch | `$4002=$46` (~1576 Hz) | 1 tone if dispatch slot byte `$03FE` == 0, 2 tones if nonzero |
| B3 | sentinel writes/read before clears, then read after clears/copies | `$4002=$38` (~1963 Hz) | **9 fixed slots**: `[baseline, $08, $09, $0A, $0B, $0C, $0D, $0E, $0F]`; each loud=survived/pass, silent=fail. Baseline loud iff all 9 immediate readbacks (8 upper pages + `$03FC`) matched; page bit loud iff page sentinel and `$03FC=$A6` survived. Slot cadence ~0.08 s; B3 slot 0 starts ~0.75 s before the first B4 tone. |
| B4 | after B3, before B2 | `$4002=$2C` (~2486 Hz) | **2 tones**: region `$E000-$E83F` then `$E840-$F24F`; loud = sum+XOR match baked constants at `$F2F0` |
| existing stage beacons | loader entry / copy stage | `$4000=$80/$A0/$C0`, `$4002=$00`, `$4003=$02` (~218 Hz) | one per stage; ignore in beacon decoding |

B1/B2/B3/B4 pitches are more than 19% away from each of the P1/P2 probe
pitches (test marker ~502, short ~805, alive ~650, finished ~1007 Hz), so
they classify as pre-roll and do not shift probe groups.

### B5 (P1 T1b)

P1 `BOARD PROBE MEM` (slot 35) runs **T1, T2, T1b, T6a, T6b, T3, T4, T5**.
T1b runs after T2's register plate and performs the same sentinel/clear
test in probe context, reported with the existing test-marker + short-tone
protocol: marker (~502 Hz), gap, 1 short (~805 Hz) = **PASS**, 2 shorts =
**FAIL**. P1 alive (~650 Hz +1 short) and finished (~1007 Hz +2 shorts)
frame the protocol. `tools/decode_probe_wav.py` reports T1b in the P1 test
list.

## B1/B2 four outcomes (nonzero-slot row)

| B1 tones | B2 tones | Meaning | Label |
|---:|---:|---|---|
| 2 | 2 | Healthy: nonzero slot reached loader at `$0207` and survived clears/copies to dispatch. | HW-observed / healthy slot path |
| 1 | 1 | Slot was already 0 at entry (data-side/menu-copy/descriptor; if B4 silent also consider flash read). | HW-observed / non-clears |
| 2 | 1 | Nonzero slot entered loader, then dispatch byte read 0 after clears/copies (RAM/loader state loss). | HW-observed / clears |
| 1 | 2 | Inconsistent: zero entry became nonzero at dispatch; re-record (wrong row/decode error/loader bug). | UNDETERMINED / re-test |

For a known slot-0 row (record 0, Alien 3) the healthy outcome is 1/1.

## B3/B4/B5 examples and pre-registered patterns

- `B3=LLLLLLLLL` = baseline + all eight pages + `$03FC` survived → distinct
  writable upper RAM in loader context.
- `B3=LSSSLSSSS` = baseline loud; pages `$08,$09,$0A,$0C,$0D,$0E,$0F` dead;
  page `$0B` loud because it aliases preserved page 3 → 2 KiB mirror.
- `B3=LLLLLLLLS` = page `$0F` dead only → page-`$0F` alias to `$07`.
- `B3=SLLLSSSLL` = only stock-touched pages `$08,$09,$0A,$0E,$0F` real.
- `B3=SSLSLSLSL` = even pages fail, odd pages pass → stuck data bit on the
  sentinel LSB.
- `B3=SSSSSSSSS` = upper RAM not storing/readback (open bus/zero/FF).
- `B4=LL` = both flash checksum regions match. Any silent bit in B4 means
  flash-read integrity at console speed failed; stop software changes.
- `B5=PASS` with `B3=LSSSLSSSS` (or any other B3/B5 mismatch) = context-
  dependent decode survives.

Full per-variant patterns and the pattern→hypothesis decoder table are in
`docs/cvt_memif_predictions_2026-12-16.md`; the exact image metadata is in
`custom_rom/np_launch11.probe.json`. The non-beacon release build omits B1–B4
and keeps only the non-beacon loader path (P1 T1b remains part of P1).

## Image metadata

`custom_rom/np_launch11.probe.json` records `"beacons": true`, the image
SHA-256, probe rows (P1 includes T1b), `b1_b2_beacons`, `b3_b4_beacons` and
the `pre_roll` description. The 2026-12-16 diagnostic candidate SHA-256 is
`95197d62ec444fde97986d7b86da4939cf6bc1c493ae84192e16517c4404d166`
(not flashed).
