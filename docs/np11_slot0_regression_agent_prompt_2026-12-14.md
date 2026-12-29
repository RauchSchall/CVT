# np_launch11 — every row launches Alien 3 on the board (2026-12-14)

Audience: the repo agent. This replaces the "second final review" items as
the top priority. The probe/decoder items from the earlier review are
parked until launches work (P1/P2 cannot run while every row starts slot 0).

Evidence labels: HW-OBSERVED / IMAGE-PROVEN / A9-PRINTED / CVT-MEASURED /
INFERENCE / UNDETERMINED.

## What happened (HW-OBSERVED, user, 2026-12-14 ~14:55)

The flashed np_launch11 image (expected: diagnostic `bed3a20c…`; the user
must confirm the readback SHA) shows a correct GAME SELECT list, and START
on **every** row, both probe rows included, starts ALIEN 3 (slot 0).

This is the same symptom as `dd40e286…` (8/8 menu3 base, HW-OBSERVED
2026-12-13). The fix applied for that (LIST_ROW/COL 9/9, commit d3ae775f)
therefore did **not** fix it on silicon (assuming the tested image carries
the 9/9 bytes, which the builder asserts). np_launch9 `fefcfd0b…` is the
last image whose rows launched their own titles on the board.

## What the source says (IMAGE-PROVEN, read from HEAD)

- `loader_v2.py`: "The menu leaves the slot index in `$0207`." The loader
  copies it to `$0F18`, then `$03FE`, and dispatches through
  `$E840,X/$E880,X`. Alien 3 is slot 0, so on the board `$0207` is 0 at
  loader entry (or the dispatch tables read as slot 0 — unlikely, because
  every other part of the chain demonstrably runs).
- `launch_identity_gate.py` computes the expected slot as
  `DESC[12*gid+7]` from the *image* and compares it with the slot cvt
  observes. It cannot see any divergence between cvt and silicon in how
  the menu produces `$0207`. It is image-vs-cvt, not image-vs-board.
- d3ae775f states "the stock launch path resolves the selected row from
  that base [LIST_ROW/COL]". Nothing in the commit shows how that was
  established (no disassembly reference, no cvt reproduction). Treat it as
  UNVERIFIED.
- The menu3 work patched more than the list base. `out/build_marius_menu.py`
  also: rewrites the cursor update into NMI-job routines at CPU `$FDD0`
  and `$FE00` (scratch byte `$03F1`, index `$03D3 & 7`); sets the renderer
  width at `$7E557` and `$7EB4D`; removes the icon clear at `$7ED2E`;
  redirects palette writes at `$7EE29…$7EF18`; replaces the scanline table
  at `$6E082`; rewrites the title pool at `$068700` and every record
  pointer; and `patch_menu` then adds titles at `$068900` and sets
  `LIST_COUNT=37`. Which of these were already in np_launch9 is not stated.

## Tasks

### P0-A  Pin down what was tested

Record in `hw_observations.json` (HW-OBSERVED, source: user): flashed SHA
(readback), the symptom above, and whether three short loader beeps were
heard when starting a probe row. P1/P2 skip beacons only when slot is
35/36, so beeps on a probe row prove slot 0 reached the loader.
Do not mark anything else as observed.

### P0-B  Dataflow of the START → `$0207` path, from the stock ROM

Using `research/evidence/rom_full/full_rom_disassembly.asm` (the stock
240-in-1 is the hardware oracle), write a table of every RAM byte and ROM
table the menu reads between the START press and the store to `$0207`:
selected row/page variables (`$03D3` and neighbours), `LIST_COUNT`, the
record table at `$0682AF`, the descriptor table at `$06C22A`, and any
bank-window setup needed to read them. For each item say whether np9 and
np11 differ. This replaces the d3ae775f claim with a mechanism or deletes
the claim.

### P0-C  Byte diff np9 vs np11

Diff `custom_rom/np_launch9.bin` (`fefcfd0b…`) against the diagnostic
np_launch11 over physical `$060000-$080000` and the stock stub region.
Map every changed range to a purpose (art, tiles, code, tables, titles,
records, descriptors). Flag every range that lies inside the P0-B
dataflow. Be explicit about the menu-code ranges patched by
`build_marius_menu.py` (cursor routines at `$FDD0/$FE00`, renderer width,
icon removal, palette redirects) and whether np9 had them.

### P0-D  Make cvt reproduce a known hardware failure

A gate is only trustworthy if it fails on images known to fail on silicon.
1. Extract `dd40e286…` from git history (the image before d3ae775f) and
   run the identity gate and the survey on it. State the result per row.
   - If cvt shows slot 0 for all rows on 8/8: cvt models the mechanism,
     9/9 fixed it in cvt, and silicon has a *second* cause. Say so.
   - If cvt launches every row correctly on 8/8: cvt has no model of the
     cause at all, and the 8/8 theory has no support.
2. Whichever it is, find what cvt does differently from the board in the
   menu. Check at least: START hold length and bounce (hardware presses
   last several frames and may repeat; how does the survey press?); the
   `LDA $1C / BNE` waits in the new cursor routines versus vblank timing;
   collisions on `$03D3` and `$03F1` between the cursor code and the
   launch stub; power-on RAM contents in the menu variables.
3. Add a regression test that FAILS on `dd40e286` and on the flashed np11
   (once cvt reproduces the failure) and PASSES on np9. Until that exists,
   do not call any image launch-gated.

### P0-E  Fallback image (build only if P0-B..D do not name the cause)

Build "np11 on np9's menu": np_launch9's menu code, art and tables
byte-identical (no menu3, no new cursor/renderer patches), plus only the
new records/descriptors/titles and the np11 loader/probes. Gate it with
the P0-D regression test. This isolates menu3 from the loader and record
changes with one flash and a high prior of working.

Optional, in the same image: a slot read-out at loader entry (N tones for
the tens digit, M for the ones digit of `$0207`, before anything else),
so a wrong slot reports itself on the next flash.

### P1  Carry-over (do after launches work)

- P1 T4/T5 cvt failure: print the first failing case; compare with
  np9's hardware-proven T4/T5; fix or label UNVALIDATED.
- Guarantee stock-proven shapes in T4/T5 (the 16-case cap and the
  2-stock-case cap may drop them); publish the included/excluded shapes.
- Decoder: nearest-target pitch classification plus a global clock-scale
  estimate; more synthetic cases; run on any real recording.
- Reconcile stale docs and `hw_observations.json`
  (`np11_preflash_signoff` still says `flashed:false`).

## Definition of done for P0

- A written dataflow for START → `$0207` with evidence labels.
- The np9→np11 byte-diff table.
- A cvt test that fails on `dd40e286` and passes on np9, with the result
  for the flashed np11.
- Either a named cause with a fix and the test passing, or the fallback
  image from P0-E, gated by that test.
- No claim of "launch-gated" without that test.
