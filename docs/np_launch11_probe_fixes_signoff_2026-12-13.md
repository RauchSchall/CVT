# np_launch11 probe-fixes sign-off (2026-12-13, not flashed)

> **SUPERSEDED (2026-12-14, slot0 regression):** current candidate is
> `custom_rom/np_launch11.bin` `d79e78bfde2edcdf1dd9b7c5d63ebb5625f5dbd315c6d548de3ac325041f39d2` (np9 re-base), release `bb7640be423709b804455cf7cabc7140c93612fa82159cd71aab597a423e1b12`.
> See `docs/np_launch11_hw_session_sheet.md` and the `np11_slot0_*` docs.


> **SUPERSEDED (2026-12-14):** the review fixes are in
> `docs/np_launch11_final_review_signoff_2026-12-14.md`. Diagnostic image
> `bed3a20c…`, release `5f6fbd48…`.


Candidate: `custom_rom/np_launch11.bin`  
SHA-256: `bed3a20cc50593022841b060da1da60c486a4fc601ef85c75de1dc178eece080`  
Build: `tools/custom_nes/build_launch_matrix.py --beacons` from
`np_launch6.bin` after `out/build_marius_menu.py` (menu3 art).  
Image source commit: `394de9ef`; tag `np_launch11_probe_fixes_2026_12_13`
contains that build plus the later gate/docs commits.

This is the **diagnostic** image. The release image is the same source
without `--beacons`: SHA-256
`5f6fbd48db9c45c22219b8cec1c5b1fc1cf6ab259ecbc3a251e70d83b4570d80`
(verifier/preflash/hw_contract PASS).

## What changed

- **Probe, not pitch-coded:** both probe rows use marker + N short tones.
  N=1 pass, N=2 fail, T2 N=class 1..5. Result groups are separated by a
  long gap, so a silent/dead test cannot shift later results.
- **Two rows:** P1 `BOARD PROBE MEM` (T1, T2, T6a, T6b, T3, T4, T5) and
  P2 `BOARD PROBE SHIM` (TW2, TS, TM1, TV1, TC). P1 needs no mapper shim;
  P2 copies UxROM/MMC1/VRC/CNROM (`$77`).
- **Probe runs from internal RAM:** both are copied to `$0208`, below
  `$0800`, so T1's `$0800/$0FFF` writes are safe. P2 ends at `$039C`.
  The copy routine lives at `$FF20` (no overlap with variants, tables or
  vectors).
- **New T2 classifier:** read-only samples, flash-alias compare, internal
  `$0A00` tag and `$6A00` reverse, then a writable-RAM writeback. It never
  writes the old `$AA/$55` pattern. The body is 199 bytes, copied to
  `$0900` (limit 256).
- **TC proves a switch:** banks are video block 5 bank 0 vs bank 2
  (`$A00000` / `$A04000`), with the builder asserting both are non-zero,
  non-`$FF` and distinct.
- **Builder assertions:** launch-base bytes `$0681D1`, `$7FF10`, `$7FF18`
  must equal the np_launch9 values; P1/P2 must stay below `$0800`; the T2
  body must be <= 256 bytes; the probe blobs must end below `$1FF0`.
- **Launch identity gate:** `tools/custom_nes/launch_identity_gate.py`
  drives the real menu and checks every row's dispatch slot (and the reset
  vector for library rows). The 8/8 menu3 regression fails it.
- **Release/diagnostic split:** `--beacons` enables loader-stage tones on
  every row. The release image omits that flag and changes nothing else.

## Gates

| gate | result | label |
|---|---|---|
| independent verifier (37 rows) | PASS | IMAGE-PROVEN |
| preflash check | PASS | IMAGE-PROVEN |
| hw_contract | VERDICT PASS | IMAGE-PROVEN |
| launch identity, default | 37/37 | CVT-MEASURED |
| launch identity, G3 + random RAM | 3/3 sweeps, 37/37 rows each | CVT-MEASURED |
| 29 custom titles, default model | 29 titles, 0 faults | CVT-MEASURED |
| P1 execution trace | T1..T5 reached, `done` reached | CVT-MEASURED |
| reproducible build | rebuild gives the same SHA | IMAGE-PROVEN |
| P2 execution trace | TW2..TC reached, `done` reached | CVT-MEASURED |
| decoder synthetic WAV | alive/finished + all codes + truncation | CVT-MEASURED |
| decoder on a cvt capture | 9 groups, alive+finished true, per-test counts stable | CVT-MEASURED |

## Extension window

The default model is unchanged. `--ext-window=ram8k|alias4k|open00|openff|
openbus|flash-alias` is opt-in; `alias4k` maps `$6000+x` to internal RAM at
`x & $0FFF`. Calibration (see
`docs/np_launch11_ext_window_findings_2026-12-13.md`):

- `a9` and `ram8k`: 240/240 stock, 29/29 custom, 0 faults — SURVIVOR.
- `alias4k`: 0/12 stock, 1/29 custom — **REFUTED**. It breaks SMB3 and the
  stock menu, and the six window users would overwrite zero page or shim
  state.
- `open00`: 3 custom faults (Contra, Dragon Warrior, Maniac) — REFUTED.
- `openff`, `openbus`, `flash-alias`: fail the stock menu — REFUTED.

SMB3 uses the window heavily in cvt: 111,987 reads / 71,246 writes over
3600 frames (default `a9`). The full report is written by
`tools/custom_nes/ext_window_gate.py`.

The cvt capture decodes as T1 FAIL (cvt's 4K mirror makes `$1000-$1FFF`
alias `$0000-$0FFF`), T2 class 4 (cvt `a9` is writable external RAM), T6a/T6b/T3 PASS, T4/T5 FAIL. P2 decodes TW2/TS/TM1/TV1/TC all PASS. T1 is the
model, not the probe. T4/T5 exercise cvt's loader/bank and CHR model and are
not a hardware prediction; the board is the oracle there.

## Hardware status

Not flashed. The previous image (`dfe2ab40...`) is on the chip; it is the
menu-mapping fix and its probe cannot be changed. Test the probe decoder on
this image before the release build.

Labels: IMAGE-PROVEN = deterministic gate; CVT-MEASURED = cvt output;
INFERENCE/UNDETERMINED where marked. No hardware result is claimed here.
