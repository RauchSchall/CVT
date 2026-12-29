# CVT memory-interface pre-registered predictions (2026-12-16)

> **Post-result note (2026-12-16, Addendum 3):** this file is preserved as the
> pre-registration that was committed before the 95197d62 flash; its text is
> not edited after results.  The hardware outcome, superseding decode
> downgrade (np9 T1/T2/T3 decode-unreliable; context-mirror2k falsified;
> static mirror2k = conservative gate model), and the fixed candidate/release
> candidate are recorded in
> `docs/cvt_memif_addendum3_results_2026-12-16.md` and
> `research/evidence/hw_observations.json`.

This file contains two pre-registrations, both written before any hardware
result for the corresponding image:

1. the earlier `7ef60b17` low-launch-layout predictions (historical,
   superseded by the below-`$0800` layout); and
2. the **Addendum 2** B1–B5 predictions for the diagnostic candidate
   `custom_rom/np_launch11.bin`
   `95197d62ec444fde97986d7b86da4939cf6bc1c493ae84192e16517c4404d166`.

For the Addendum 2 image, **no hardware result exists yet** (UNTESTED; do not
flash unless requested). Everything below is **CVT-MEASURED**, not validation.
Machine-readable decode: `research/evidence/memif_addendum2_predictions_2026-12-16.json`.

## Addendum 2 predictions for `95197d62…` (diagnostic image, all rows)

Image: `custom_rom/np_launch11.bin` (`--beacons`), SHA-256
`95197d62ec444fde97986d7b86da4939cf6bc1c493ae84192e16517c4404d166`.
Row used for the table: **P1 `BOARD PROBE MEM` (record 29, slot 35)**, so a
healthy slot gives B1 = 2 tones and B2 = 2 tones. On the slot-0 row (record
0, Alien 3) the healthy counts are B1 = 1 and B2 = 1; B3/B4 are independent
of the row. B5 (T1b) exists only in P1.

Beep order in the loader (fixed, all rows; stages with volume-0 control are
inaudible in CVT): B1 → stage → clear/copies → B3 (9 slots) → B4 (2 regions)
→ B2 → dispatch. Pitches are distinct (`$4002` low byte, `$4003=0`):
B1 `$5C` (~1203 Hz), B2 `$46` (~1576 Hz), B3 `$38` (~1963 Hz), B4 `$2C`
(~2486 Hz); the existing stage beacons use `$4002=0/$4003=2` (~218 Hz).
Loud = `$4000=$BF`, silent/fail = `$4000=$20`.

B3 notation is 9 characters in slot order
`[baseline, $08, $09, $0A, $0B, $0C, $0D, $0E, $0F]`:
`L` = loud/pass, `S` = silent/fail. The baseline slot is loud iff all nine
immediate sentinel readbacks (`$08CE..$0FCE`, `$03FC`) matched; each page bit
is loud iff that page's sentinel **and** `$03FC=$A6` survived the loader
clears. B4 is two characters for regions `$E000-$E83F` and `$E840-$F24F`
(`LL` = both checksums match baked constants at `$F2F0`; a silent bit means
console-speed flash-read mismatch). B5 is P1 T1b: `PASS` (1 short tone) iff
all eight upper sentinels and `$03FC` survived both baseline and simulated
clears after the T2 register plate; `FAIL` (2 short tones) otherwise.

| Variant (CLI) | Mechanism / register-or-address condition | B1 | B2 | B3 `base+08..0F` | B4 | B5 (T1b) | P1 T1 |
|---|---|---:|---:|---|---|---|---|
| `full4k` (default) | 4 KiB distinct program RAM `$0000-$0FFF`; no alias | 2 | 2 | `LLLLLLLLL` | `LL` | PASS | PASS |
| `full4k-mirror1000` (`--low-ram-mirrors-1000`) | `$1000-$1FFF` mirrors `$0000-$0FFF` (A9 p.15 mapping hypothesis); `$0800-$0FFF` remains distinct | 2 | 2 | `LLLLLLLLL` | `LL` | PASS | FAIL |
| `mirror2k` (`--ram-decode mirror2k`) | `$0800-$0FFF` aliases `$0000-$07FF` (`a & $07FF`) in every state | 2 | 2 | `LSSSLSSSS` | `LL` | FAIL | FAIL |
| `mirror1k` (`--ram-decode mirror1k`) | all 4 KiB repeats modulo 1 KiB (`a & $03FF`); **degenerate**: stock/custom menu faults at CPU `$7` before any row runs | — | — | — (no WAV) | — | — | — |
| `open-upper-bus` (`--ram-decode open-upper-bus`) | `$0800-$0FFF` writes lost; reads return the open-bus latch | 2 | 2 | `SSSSSSSSS` | `LL` | FAIL | FAIL |
| `open-upper-zero` (`--ram-decode open-upper-zero`) | `$0800-$0FFF` writes lost; reads return `$00` | 2 | 2 | `SSSSSSSSS` | `LL` | FAIL | FAIL |
| `open-upper-ff` (`--ram-decode open-upper-ff`) | `$0800-$0FFF` writes lost; reads return `$FF` | 2 | 2 | `SSSSSSSSS` | `LL` | FAIL | FAIL |
| `stock-pages-only` (`--ram-decode stock-pages-only`) | only stock-touched upper pages `$08,$09,$0A,$0E,$0F` real; `$0B-$0D` open-bus/writes lost | 2 | 2 | `SLLLSSSLL` | `LL` | FAIL | PASS |
| `stuck-bit0-upper` (`--ram-decode stuck-bit0-upper`) | data bit 0 forced to 0 on accesses in `$0800-$0FFF` | 2 | 2 | `SSLSLSLSL` | `LL` | FAIL | FAIL |
| `page0f-alias07` (`--ram-decode page0f-alias07`) | only `$0F00-$0FFF` aliases `$0700-$07FF`; **FALSIFIED** by held-out `1dd2cd8b` | 2 | 2 | `LLLLLLLLS` | `LL` | FAIL | PASS |
| **`context-mirror2k`** (`--ram-decode context-mirror2k`, new) | **register-conditioned hypothesis**: decode is `mirror2k` iff (`$4100=$77` and `$4105=$4106=$4107=$4108=$4109=$410A=$410B=$00`), otherwise `full4k`. The menu/custom stub leaves that plate at loader entry, so loader B3 sees `mirror2k`; the launch blob or probe T2 plate writes bank registers (`$4107/$410A/$4100` etc.) that leave the plate, so T1b after T2 sees `full4k`. | 2 | 2 | `LSSSLSSSS` | `LL` | PASS | FAIL |

Notes on the predicted patterns:

- `mirror2k` page `$0B` is loud because `$0BCE` aliases `$03CE`, and the
  loader preserves page 3; `$08,$09,$0A,$0C,$0D,$0E,$0F` die under the clear.
- `stock-pages-only` baseline is silent because pages `$0B-$0D` cannot store
  their immediate sentinels; after the clears only the five real pages are
  loud.
- `stuck-bit0-upper` baseline is silent; even-numbered pages (`$08,$0A,$0C,
  $0E`, whose `$A5^page` sentinel is odd) fail, odd-numbered pages survive.
- `page0f-alias07` page `$0F` dies because `$0FCE` maps to `$07CE` and the
  low-page clear zeroes it.
- `context-mirror2k` is the only variant where **B5 differs from B3**: the
  loader context is `mirror2k` (`B3=LSSSLSSSS`) while the post-T2 plate is
  `full4k` (`T1b PASS`). P1 T1 runs before the T2 plate, so it still fails in
  that variant; this is a prediction of the diagnostic image, not a finding.
- `mirror1k` cannot reach a row in CVT (stock 240 itself faults at CPU `$7`),
  so no B1–B5 beacons exist; it is retained only as a degenerate alias model.
- CVT context-variant note: launch identity is 37/37 for `full4k` and
  `mirror2k`; under `context-mirror2k` the P2 probe row (record 30) fails
  because its legacy diagnostic template is deliberately copied to high RAM
  while the loader plate is still `mirror2k`. That probe-only row is not a
  game row; P1 and all 29 library rows behave as above.

## Hardware result decoder: pattern → hypotheses that survive

Record a WAV starting before START; use `tools/decode_probe_wav.py` for P1/P2
and count loader beacon tones by pitch/order (see the session sheet for the
B3 slot grid: 9 slots, 0.08 s nominal per slot, anchored on the two B4 tones).
“Silent” below means the fail/no-tone outcome for B3/B4; for B1/B2 the
slot-check outcome is **1 tone for slot 0, 2 tones for a nonzero slot**, so
for a known nonzero-slot row “B1 silent” in Addendum 2 §5 means B1 = 1 tone
(slot already 0) and “B2 silent” means B2 = 1 tone (slot lost by dispatch).

| Observed pattern | Interpretation | Hypotheses surviving / next action |
|---|---|---|
| B4 has any silent region | Flash-read integrity at console speed failed in that region (`$E000-$E83F` first, `$E840-$F24F` second) | Flash/read path fault. Stop software/RAM changes; check device/read timing. B1/B2/B3 may be secondary. |
| Known nonzero slot: B1 = 1 tone | `$0207` was already 0 at loader entry | Data-side/menu-copy/descriptor fault (or flash read of the record/descriptor). Stop RAM-alias theories unless B4 is also silent. |
| B1 = 2, B2 = 1, B3 shows dead upper pages | Slot was nonzero at entry and lost by dispatch; B3 gives the alive/dead page map | Alias/persistence in the loader’s context. Place state below `$0800` in the pages B3 says survive (current low layout already does). |
| B1 = 2, B2 = 1, B3 all `L` (`LLLLLLLLL`) | Slot lost although upper sentinels survived | Something else in the loader (page-3 clear, K-byte step, code size/order); bisect those, not the upper-RAM decode. |
| B1/B2 healthy, B3 `LLLLLLLLL`, B5 `PASS`, B4 `LL` | Distinct writable upper RAM in both loader and post-T2 contexts | No upper-RAM decode fault explains a wrong game. Fault is after dispatch (shim/game payload/other), or data-side if B1 was 1. |
| B3 `LSSSLSSSS`, B5 `FAIL` | Static `mirror2k` in both contexts (`$0B` survives only because page 3 is preserved) | Static 2 KiB mirror hypothesis survives for both contexts; keep all game state below `$0800`. |
| B3 `LSSSLSSSS`, B5 `PASS` | Loader/menu context mirrors, probe/launch-plate context is 4 KiB | **Context-dependent decode** hypothesis survives (B5 differs from B3). This is the pattern that reconciles loader-slot failures with a post-plate T1 PASS. |
| B3 `LLLLLLLLL`, B5 `FAIL` | Loader context is distinct but probe context is not | Reverse context dependence or probe-context corruption; investigate the probe plate/value rather than declaring upper RAM safe. |
| B3 `LLLLLLLLS`, B5 `FAIL` | Only page `$0F` aliases page `$07` | Page-`$0F` alias survives as a partial alias (already falsified for `1dd2cd8b` as a complete explanation); never place state in `$0F`. |
| B3 `SLLLSSSLL`, B5 `FAIL` | Only stock-touched pages (`$08,$09,$0A,$0E,$0F`) are real; `$0B-$0D` fail | Partial/stock-pages decode survives; avoid `$0B-$0D`; B5 fails because it requires all eight pages. |
| B3 `SSSSSSSSS`, B5 `FAIL` | Upper 2 KiB does not store/readback (open bus/zero/FF class) | Upper RAM unusable/unreliable; keep all state below `$0800`. |
| B3 `SSLSLSLSL`, B5 `FAIL` | Even pages fail, odd pages pass (sentinel bit pattern) | Stuck data-bit / partial corruption class (here bit 0); treat upper RAM as unreliable for state. |
| B5 differs from B3 in any other way | Loader and probe contexts disagree | Context-dependent decode hypothesis survives; use the B3 map for loader state and B5/T1 for the post-plate context. |
| All loud and B1/B2 healthy but game wrong | All diagnostic bits pass | Fault is after dispatch (shim/game/after-plate), not a slot/upper-RAM clear failure at loader entry. |

---

## Historical pre-registration for `7ef60b17` (2026-12-16)

Committed before any hardware result for
`custom_rom/np_launch11.bin` at
`7ef60b17c9289e2121ef985a970cbca9d4b831aab61a0bfc281e08e9c2ec04b8`.
These are **CVT-MEASURED predictions**, not validation. Labels: CVT-MEASURED /
HW-OBSERVED / UNTESTED.

`7ef60b17` is the low-launch-layout image: slot `$03FE`, params `$03F0`,
launch/variant blobs `$0300`, page 3 preserved; shims/state were still in the
old upper-RAM layout (`$0800-$08BF` / `$0A20-$0EFF`). It was not flashed.
The next diagnostic candidate now carries the below-`$0800` layout, B1/B2
beacons, and the Addendum 2 B3/B4/B5 diagnostics above.

| Variant | T1 probe | 37-row launch identity | Faulting rows | Shim launch |
|---|---|---|---|---|
| full4k (default) | PASS | 37/37 | 0 | 8/8 |
| mirror2k | FAIL | 27/37 | 10 | 2/8 |
| mirror1k | NO_WAV (menu boot fault) | 0/37 | 37 | 0/8 |
| page0f_alias_07 (falsified) | PASS | 35/37 | 0 | 8/8 |
| open-upper-bus | missing | 0/37 | 37 | 0/8 |
| open-upper-zero | missing | 0/37 | 37 | 0/8 |
| open-upper-ff | missing | 0/37 | 37 | 0/8 |
| stock-pages-only | PASS | 27/37 | 10 | 3/8 |
| full4k-mirror1000 | FAIL | 35/37 | 0 | 8/8 |
| stuck-bit0-upper | missing | 15/37 | 11 | 1/8 |

The full row/fault records and per-variant T1 details are in
`research/evidence/memif_addendum_matrix_2026-12-16.json`.

Interpretation if `7ef60b17` had been flashed:

- Under mirror/alias predictions, NROM/MMC3 rows launch their own titles while
  shim rows (MMC1/CNROM/VRC/UxROM/Mega Man) still fault because the upper-RAM
  shims are still at `$0800+`; P1/P2 T1 fails.
- If every row had again launched Alien 3, the slot-path-through-upper-RAM
  explanation would be wrong and the cause would be data-side or flash-read
  side.
- `page0f_alias_07` was already falsified by held-out `1dd2cd8b`; its 7ef row
  is retained only as a historical fit, not as a surviving prediction.
- `mirror2k` is not consistent with the np9 T1 PASS; Addendum 2 reclassifies
  that PASS as a strong real alias test (the historical "amplitude-only"
  caveat is superseded). Static mirror2k remains a conservative gate model.
- `mirror1k` cannot even boot the stock menu in CVT; it is documented as a
  rejected/degenerate alias model, not a validation claim.
