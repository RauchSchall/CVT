# np_launch11 `eae3169e` review: fixes before the flash (agent prompt, 2026-12-14)

Reviewed at main e6ddfa87: probe_gen.py, decode_probe_wav.py, launch_identity_gate.py, ext_window_gate.py, loader_v2.py
(beacons), build_launch_matrix.py, the ext-window findings, the probe-fixes sign-off and the session sheet. The chip is
unsoldered and nothing is flashed, so rebuilding is cheap; a wrong probe is not. Evidence labels as before.

What is good and stays: probe from internal RAM, P1/P2 split, count/gap protocol, T2 classifier structure, TC
distinct-bytes assert, launch-identity gate, build assertions, commit plus tag, `alias4k` refutation (the stock menu works
on silicon and fails under it).

## P0. The diagnostic beacons collide with the probe audio

`--beacons` is on for every row, including P1 and P2. The loader's `beacon` routine writes `$4000` = `$80/$A0/$C0`,
`$4003=$02`, waits 0.18 s and never writes `$4015=0`. So on hardware three extra tones sound before the probe's own "alive"
group (loader entry, after the RAM clear, after the copies). Consequences for tools/decode_probe_wav.py:
- It assumes group 0 is "alive" (marker + exactly 1 short). The beacon-to-alive gap is about 0.1 s, below GROUP_GAP
  (0.25 s), so the beacons probably merge into group 0: `alive` reports False and the count is wrong. If a gap exceeds
  0.25 s instead, every test is shifted by one group.
- The synthetic selftest has no beacons, and cvt's capture probably does not render them, so neither exercised this.
Fix:
1. Build P1 and P2 without loader beacons (the probe has its own audio). Keep beacons on library and diagnostic launch rows.
2. Make the decoder anchor on the alive group by shape (marker + 1 short at the alive pitch, see 3), ignore everything before it
   and report "N pre-roll tones" separately. Add beacon blips (three ~0.07 s tones 0.1 s apart) before the alive group to the
   synthetic WAVs and to the truncated case.
3. Make the finished group unambiguous. It is marker + 3 shorts, and T2 class 3 is also marker + 3 shorts, so a probe that
   dies right after T2 (the second test in P1) is read as "finished" and T2 as missing. Give alive and finished their own
   marker pitch or length, and not 3 shorts.

## P0. The counts are carried by 109 Hz tones, and the doc says otherwise

emit_result uses `$4003=$04` for the N short tones = 109 Hz; the marker `$02` = 218 Hz. The session sheet says 73/109 Hz are
no longer used. The synthetic selftest uses 436 Hz shorts, so it never tests the real pitch. Move marker and shorts to
about 400-900 Hz (for example `$4003=$01` with a `$4002` offset), update the sheet, and make the synthetic WAV use the real
pitches and a noise floor. The decoder's 10 ms envelope window is fine for these; it was not for 73 Hz.

## P1. T2

1. Size is gone. cvt cannot tell 4K from 8K and the board decides Maniac Mansion (it faults under 4K in cvt). The flash
   is the only chance to measure it. After class 4, write address-unique tags with safe values at `$6000+k*$100+5`
   (k=0..31), read back, and emit a second group: 1 = 8K, 2 = 4K, 3 = 2K, 4 = other. Do not use `$AA $55 $A0 $80 $30
   $F0 $90 $98 $10 $20 $B0`.
2. The flash-alias compare is wrong: the sample address is `$6000 + k*$200 + k` (the pointer plus Y), but the expected byte
   is `image[k*$200]`. A real flash alias would fall through to class 5, not class 2. Use `LDY #0` for the read or add `k`
   to the expected offset, and state which flash address `$6000` would map to under the active bank registers (an A[12:0]
   alias needs the high bits stated, not assumed).
3. The reverse test writes `Y EOR $5A`, which includes `$55` at `$6A0F`. Harmless alone, but avoid it (`EOR #$5C`).
4. Class 4 means "stable writable window, not an alias of `$0A00`". It does not say the storage is a separate chip.
   Write that in the sheet: the evidence is "real RAM, independent of `$0000-$0FFF`", whose package (on-die or external)
   is not determined.

## P1. cvt and the evidence

- cvt's P1 result is T1 FAIL because cvt mirrors `$1000-$1FFF` onto `$0000-$0FFF`. np_launch9's T1 PASSED on hardware
  (HW-OBSERVED), so cvt is wrong about the oracle and has been since np9. "T1 is the model" is correct, but fix the model
  (reads of `$1000-$1FFF` must not return `$0000-$0FFF` data; pick open bus and say it is INFERENCE), then re-run the
  stock 240, the six known-good custom titles and the 29-title sweep.
- `open00` is documented as refuted because Contra GS, Dragon Warrior and Maniac fault. None of those three is proven
  good on silicon (Contra GS failed on np9, the other two are untested), and the gate's own rule is "fails a title that works
  on silicon". The correct basis for refuting open models is the np9 probe running from `$6100` (HW-OBSERVED). Re-word the
  findings and keep the faults as "titles that need real RAM here", not as calibration.
- Row D (Bomberman in program block 0) disappeared from the matrix to make room for P2: the builder has no D, the sheet
  lists A, B, F, G, C, E. Say so in the sign-off, with what D would have told us, and confirm E covers block 0.

## P1. Release image

The release image (`7fa4fd87...`) is not the diagnostic image minus a tone: removing the beacon code shifts the loader. Run
the full gate set on it, not only verifier/preflash/hw_contract: launch identity (default, G3, random), the 29-title sweep, and
the P1/P2 execution traces. State in the sheet the plan: flash the diagnostic image now, and what a second flash for the
release image costs, so the choice is made before soldering.

## P1. Hardware results already on the chip

`dfe2ab40...` is on the chip. If it has been run, record what happened in hw_observations.json before it is overwritten:
does every row start the right title (the 9/9 menu fix), which of the six known-good titles run, any new failure. Also
record the earlier `dd40e286` observation ("every title started Alien 3") as HW-OBSERVED if it was seen.

## Report
Per item: before/after, evidence labels, and the final bin SHA-256 for the diagnostic and release images. Do not call
`eae3169e` ready until the P0 items are green with beacon blips in the synthetic recordings.
