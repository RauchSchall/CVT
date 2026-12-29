# np_launch11 final-review sign-off (2026-12-14)

> **SUPERSEDED (2026-12-14, slot0 regression):** current candidate is
> `custom_rom/np_launch11.bin` `d79e78bfde2edcdf1dd9b7c5d63ebb5625f5dbd315c6d548de3ac325041f39d2` (np9 re-base), release `bb7640be423709b804455cf7cabc7140c93612fa82159cd71aab597a423e1b12`.
> See `docs/np_launch11_hw_session_sheet.md` and the `np11_slot0_*` docs.


Source: `tools/custom_nes/build_launch_matrix.py` on the menu3 base.  
Diagnostic image (beacons): `custom_rom/np_launch11.bin`  
SHA-256 `bed3a20cc50593022841b060da1da60c486a4fc601ef85c75de1dc178eece080`  
Release image (no beacons): SHA-256
`5f6fbd48db9c45c22219b8cec1c5b1fc1cf6ab259ecbc3a251e70d83b4570d80`

Neither image is flashed. The chip holds `dfe2ab40…` and is unsoldered.

## Before/after, per review item

| item | before | after | evidence |
|---|---|---|---|
| P1/P2 beacons | three loader beeps merged into the probe's alive group | loader beacon code skips slots 35/36; library/other diagnostic rows keep beacons | IMAGE-PROVEN (loader source) + synthetic pre-roll test |
| decoder beacon handling | assumed group 0 = alive | anchors on the alive marker pitch, ignores/report pre-roll, synthetic adds 3 beacon blips | CVT-MEASURED (selftest) |
| finished ambiguity | marker+3 shorts, same as T2 class 3 | finished has its own ~1007 Hz marker + **2** shorts | IMAGE-PROVEN + selftest |
| pitches | masker `$02` 218 Hz, shorts `$04` 109 Hz | ~502/~805/~650/~1007 Hz, written via `$4002` | IMAGE-PROVEN + selftest |
| T2 size | gone | after class 4, a second group: 1=8K, 2=4K, 3=2K, 4=other; tags `$41-$60` at `$6005+k*$100` | IMAGE-PROVEN; cvt decodes 8K |
| T2 flash compare | read at `$6000+k*$200+k`, expected `image[k*$200]` | read at Y=0; model stated as XA=0 / A[12:0]=addr-$6000 / high bits 0 | IMAGE-PROVEN |
| reverse tag | `EOR #$5A` included `$55` | `EOR #$5C` | IMAGE-PROVEN |
| class 4 wording | "separate writable RAM" | "real writable RAM independent of `$0000-$0FFF`; package not determined" | docs |
| cvt `$1000-$1FFF` | alias of `$0000-$0FFF`, so T1 FAIL | open-bus latch, no store (INFERENCE); T1 PASS | CVT-MEASURED: stock 240/240, custom 29/29 |
| open00 refutation | cited three custom faults as calibration | re-worded: those titles need real RAM here; the open-model refutation is the np9 probe from `$6100` (HW-OBSERVED) | docs |
| row D | removed silently | documented; E is the block-0 control; D would have tested a custom Bomberman payload in block 0 | docs |
| release gates | verifier/preflash/hw_contract only | full identity 3/3 sweeps, 29-title 0 faults, P1/P2 reach `done` | CVT-MEASURED |
| chip results | dfe2ab40 recorded only as flashed | chip unsoldered before a result was reported; dd40e286 all-rows-Alien stays HW-OBSERVED | HW-OBSERVED / UNMEASURED |

## Gate results

| gate | diagnostic | release | label |
|---|---|---|---|
| independent verifier (37 rows) | PASS | PASS | IMAGE-PROVEN |
| preflash_check | PASS | PASS | IMAGE-PROVEN |
| hw_contract | VERDICT PASS | VERDICT PASS | IMAGE-PROVEN |
| launch identity default | 37/37 | 37/37 | CVT-MEASURED |
| launch identity G3 + random | 3/3 sweeps | 3/3 sweeps | CVT-MEASURED |
| 29 custom titles | 29, 0 faults | 29, 0 faults | CVT-MEASURED |
| P1 execution | reaches `done` (`$057B`) | reaches `done` | CVT-MEASURED |
| P2 execution | reaches `done` (`$0311`) | reaches `done` | CVT-MEASURED |
| decoder synthetic | PASS (beacons, real pitches, noise, class4+8K, truncated) | n/a | CVT-MEASURED |
| rebuild | byte-identical | byte-identical | IMAGE-PROVEN |

## Known cvt limits (not probe failures)

- P1 T4/T5 fail under cvt's bank/CHR model; T3 and all of P2 pass. The board
  is the oracle for T4/T5.
- cvt's APU capture merges the two finished shorts into one; the PC trace
  shows the finished loop executes twice. The synthetic recording validates
  the decoder's 2-short expectation.
- `alias4k` remains REFUTED by the stock menu (works on silicon, fails under
  the model). `open00` faults Contra/Dragon Warrior/Maniac; that is a
  "needs real RAM here" observation, not the calibration proof.

## Hardware plan / cost

1. Flash the diagnostic image, read back twice, test P1/P2 and the rows.
2. The release image is not "diagnostic minus a tone": removing the beacon
   code moves the loader, hence its own gate run. It is a **second flash**;
   decide whether that cycle is acceptable before soldering.

Do not call either image ready until the P0 items above are green on the
board (alive + finished detected, T2 class/size, P2 all pass).
