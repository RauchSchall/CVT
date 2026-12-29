# np_launch11: probe and session fixes (agent prompt, 2026-12-13 night; status updated 23:20)

## STATUS UPDATE (after commits up to 13c04d2b, 23:07)
np_launch11 `dfe2ab40...` is ALREADY FLASHED (two readbacks match). The probe in it cannot change. So:
- Everything below marked "probe" or "decoder" applies to the NEXT image. For THIS flash, build the slot decoder in
  section "Decode the flashed probe" and use it.
- The commit says the pre-flash dump matched "the previously flashed dd40e286 image", and d3ae775f says the 8/8 menu base
  "handed loader slot 0 to every row and every title started Alien 3". If that was seen on hardware, it is a HW-OBSERVED
  result missing from hw_observations.json (dd40e286 is still `flashed: false`), and it means the cvt gate "37/37 rows
  reach and menu=ok" did not catch a launch-identity bug. Add the identity gate below and record the observation.
- SMB3 (works on silicon) shows 142,757 reads / 92,249 writes to `$6000-$7FFF` in cvt over 3600 frames. If
  `$6000+x` were the internal RAM at `x & $0FFF`, SMB3 would be overwriting its own zero page, stack and OAM, so a
  plain internal alias is unlikely. Keep `alias4k` as a model to calibrate (it should fail SMB3 in cvt; if it does,
  record it as REFUTED), but do not treat it as the lead. The cross-write test in the new T2 stays, because it is the only
  way to tell a second 4 KiB from the same 4 KiB.

## Decode the flashed probe (np_launch11 dfe2ab40) by TIME SLOT, not by beep count
Each result occupies one fixed slot of about 0.18 s (the delay loop runs whether or not the tone is audible), so a silent
result does not shift the later ones. Anchor on the first audible onset (T1 is always audible), then classify 12 slots of
the measured slot length (measure it from the recording; PAL/NTSC and the VT18 clock may differ). Pitch is the pulse
timer `((code & 7) << 8)`: 218 Hz, 109 Hz, 73 Hz, or silent. Per slot:

| slot | test | pass | fail |
|---|---|---|---|
| 1-4 | T1, T3, T4, T5 | 218 Hz | 73 Hz |
| 5 | T6a | 218 Hz | 109 Hz |
| 6 | T6b | 73 Hz | silent |
| 7 | TW2 | 73 Hz | silent |
| 8, 9 | TS, TM1 | 218 Hz | 109 Hz |
| 10 | TV1 | 73 Hz | silent |
| 11 | TC | 218 Hz | 109 Hz |
| 12 | T2 | 4K = 109 Hz, 2K = 218 Hz, 1K = 436 Hz | 8K = SILENT, fail = SILENT |

Known ambiguity that no decoder can remove: a silent slot 12 means "8K" or "fail" or "the probe stopped earlier".
Report it as such, and use the library rows that depend on the window size (Maniac Mansion needs a 4K patch in cvt) as the
tiebreak. 73 Hz and 109 Hz are below what a small handheld speaker reproduces; use a line-in or a loud-enough recording
and report the per-slot level and the 2nd/3rd harmonic so "silent" is not confused with "quiet". Validate the decoder on a
synthetic WAV built from this table (all-pass sequence, T6b fail, T2 8K, truncated after slot 7) before it touches the real
recording. Replace tools/decode_probe_wav.py (it expects 7 beeps, treats `$4003` as the period and cannot see below 100 Hz).

Context: the board has NO separate SRAM chip; the VT18 has 4 KiB internal program RAM plus 2 KiB video RAM (A9 p.2, p.4).
A9 p.15 shows `$6000-$7FFF` only as an "Extension RAM area" selected by the X67CSB output; what answers on it is board
wiring. A9 p.27: with FWEN=0 (our loader) writes to `$6000-$7FFF` do not assert XRWB. The np_launch9 probe did execute
from `$6100`, so SOMETHING stores bytes there. The leading candidate, and the one that fits "internal RAM only", is that
`$6000-$7FFF` is the internal 4 KiB RAM seen twice (`$6000+x` = `$0000+(x & $0FFF)`). Treat this as INFERENCE until
measured. Evidence labels everywhere: HW-OBSERVED / IMAGE-PROVEN / A9-PRINTED / CVT-MEASURED / INFERENCE.

Reviewed against main at 3e4b2de6 (tools/custom_nes/probe_gen.py, tools/decode_probe_wav.py,
docs/np_launch11_hw_session_sheet.md) and the 12-test list you reported for np_launch11 `dfe2ab40...`.

## P0. The beep code cannot be decoded as designed

`$4003` is not a period. Bits 2:0 are the timer HIGH bits; bits 7:3 are the length-counter load, which is ignored here
because `$4000=$BF` sets the halt bit. With `$4002=0` the pulse timer is `(code & 7) << 8`, and a pulse timer below 8 is
silent. Computed for every code in the probe:

| audible result | codes |
|---|---|
| 218 Hz | `$02 $0A $12 $1A $22 $2A` (T1/T3/T4/T5 pass, T6a pass, T2 2K, TS/TM1/TC pass) |
| 109 Hz | `$0C $14 $1C $24 $2C` (T6a fail, T2 4K, TS/TM1/TC fail) |
| 73 Hz | `$06 $0E $16 $26` (T1/T3/T4/T5 fail, T6b pass, TW2 pass, TV1 pass) |
| SILENT | `$10 $18 $20 $28` (T2 fail AND T2 8K, TW2 fail, T6b fail, TV1 fail) |

Consequences:
- T2 reporting 8 KiB (`$18`) is silent, the same as T2 fail (`$10`), and the same as the probe dying earlier.
- A silent FAIL shifts the beep count, so every later result is mislabelled.
- Only three audible pitches exist; T1 pass, T6a pass, TS pass are all 218 Hz, and T3 fail equals T6b pass equals TW2 pass.
- Beeps have no gap: `report`/`report_pitch` end with `$4015=0` and the next test starts microseconds later, so
  consecutive same-pitch beeps (T1,T3,T4,T5 all passing) merge into one tone. Your own note says cvt's APU capture
  merges the beeps.
- tools/decode_probe_wav.py is stale and wrong: EXPECTED has 7 entries (probe has 9 in the repo, 12 in your list),
  T2 is still "`$10` absent (PASS)", it keeps the LAST 7 beeps, it treats `$4003` as the whole period
  (expects 37 kHz for `$02`, actual 218 Hz), and its autocorrelation search stops at 100 Hz so 73 Hz cannot be found.

Fix (design for a person with a phone recording):
1. Encode by COUNT and GAP, not by pitch. Per test: one long marker tone (fixed pitch, ~0.30 s), 0.15 s silence,
   then N short tones (~0.10 s, fixed other pitch, 0.10 s gaps) where N is the result code, then 0.50 s silence.
   Result codes: pass = 1, fail = 2; T2 class = 1..5 (see P1). Never encode a result as silence.
2. A first "probe alive" sequence before T1 and a distinct "probe finished" sequence after the last test, so an empty or
   truncated recording is distinguishable from a result.
3. Rewrite the decoder: segment by silence (>= 0.25 s = test boundary, >= 0.07 s = intra-test gap), count short tones per
   group, compare group count to the number of tests the build declares (emit it from the builder into a JSON next to
   the bin). Validate it on a synthetic WAV generated from the same table AND on a cvt capture with the gap added.
   Any missing group is reported as "probe stopped after Tn", not shifted.
4. Optional: also show the results on screen (for example as colour bars or hex digits via the menu font) if the loader's
   text routine can be reused cheaply. The audio path above must stand on its own.

## P0. T2 does not answer the question, and the probe is not independent of `$6000+`

- T2 sizes a flat window (8K/4K/2K/1K) by modulo aliasing. It cannot say WHAT answers: a separate 4 KiB chip and the
  internal 4 KiB RAM both give "4K". The question that matters is whether `$6000+x` and `$0000+(x & $0FFF)` are the same
  storage.
- New T2 classifier (all with FWEN=0; run from internal RAM; write the verdict last):
  1. Read-only: sample 16 addresses across `$6000-$7FFF` twice. Compare with the flash bytes at XA=0 (flash alias),
     with internal RAM (after step 2), and with each other (open bus decays or repeats the last bus value).
  2. Tag internal RAM: write address-unique tags to a scratch page that holds no probe code, loader state or shim RAM
     (`$0A20-$0FFF` is shim RAM; `$0900` is a candidate if the map confirms it is free), then read the same offset at
     `$6000` and `$7000` (for example `$6900`, `$7900`). A match means ALIAS.
  3. Reverse: write a different tag through `$6x00`, read internal `$0x00`.
  4. Only if 1 shows the window is not a flash alias: the existing 256-byte-block map for size.
  5. Do NOT run any FWEN=1 store test unless step 1 ruled out a flash alias. Never write `$AA $55 $A0 $80 $30 $F0 $90
     $98 $10 $20 $B0` to `$6000-$7FFF`; build the tags from a safe set.
  Verdict classes (report with the count code from P0): 1 open bus / unstable, 2 flash alias, 3 internal alias (4K),
  4 separate writable RAM (contradicts the board), 5 other / inconsistent.
- Move ALL probe code and tables to internal RAM. PROBE_COPY_ASM still copies six pages to `$6100-$66FF` and jumps
  there. If `$6000-$7FFF` is an alias of internal RAM, that code overlays `$0100-$06FF` (stack page, loader parameters)
  and any JSR near `$01F8` corrupts probe bytes; if it is open bus the probe is silent. Choose a layout that avoids T1's
  addresses (`$0000`, `$0800`, `$0FFF`), the stack, `$03F0-$03FD`, probe zero page, the T2 scratch page and the shim RAM
  (`$0A20-$0FFF`). Assert disjointness in the builder. Assert `len(t2code) <= 256` (the copy truncates at 256).
- Split the probe into two menu rows so one hang does not erase everything and each fits internal RAM:
  - P1 "BOARD PROBE MEM": T1 (add an offset-mapping check for the A9 p.15 "RAM `$1000-$2000` mapping" entry), T2
    classifier, T6a, T6b, T3, T4, T5.
  - P2 "BOARD PROBE SHIM": TW2, TS, TM1, TV1, TC.
  Order each row so the highest-value, lowest-risk tests run first. A row costs no extra flash.

## P0. cvt: the same question, answered offline now

Add `--ext-window=ram8k|alias4k|open00|openff|openbus|flash-alias` (default unchanged) with `alias4k` meaning every access
to `$6000-$7FFF` hits internal RAM at `addr & $0FFF`.
1. Calibrate on the proven side first: stock 240/240 and the six working custom titles under every model. A model that
   fails a title that works on silicon is refuted; keep the survivors.
2. For the survivors run all 29 titles and report, per title: writes to `$6000-$7FFF`, which land on the shim footprint
   `$0A20-$0FFF`, the K byte `$0F0C`, shim state `$0F00-$0F0C`, the loader parameters `$03F0-$03FD`, or the title's own
   zero page/stack/OAM page.
3. The five titles your earlier survey says write `$6000-$7FFF` (Metroid, Bionic, Battle Chess, Contra GS, Solar Wars)
   are five of the seven titles that failed on np_launch9. If `alias4k` survives calibration, a write to `$6D00` lands on
   the MMC1 shim at `$0D00` and a write to `$6F00` lands on the shim state. Check this first.
4. Check the claim in docs/np_launch11_hw_session_sheet.md and probe_gen.py that "SMB3 works while using `$6000-$7FFF`
   heavily". Give the cvt access counts (reads, writes, address range). If true, SMB3 works on silicon while writing
   there, which argues against a plain internal alias; if false, remove the sentence, because it is currently being used
   as evidence.
5. `--sram=...` in the earlier gates is superseded by this switch. The earlier "`--sram=none` refuted" result only
   shows that cvt's unbacked-read policy breaks the stock menu; it does not show an SRAM chip exists.

## P1. Gates that would have caught the 8/8 menu bug
- Launch identity: drive the REAL menu in cvt (cold boot, cursor moves across all six pages, START) for every one of the
  37 rows and assert that the title that starts is the one on the row: hash the PRG bytes the reset vector points at
  and the CHR bank, compare to the expected payload, and check the on-screen title string. "reach and menu=ok" is not
  enough. Run it for the default, G3 and random-RAM sweeps.
- Assert in the builder that the cursor/launch-base bytes (`$0681D1`, `$7FF10`, `$7FF18`) equal the np_launch9 values and
  fail the build otherwise.
- Probe TC: `e0 = image[0xA00000]` and `e1 = image[0xA02000]` are baked from the image; assert `e0 != e1` and neither
  is `$00` or `$FF`, otherwise TC can pass without testing the bank switch.
- Probe size: the assert only guards `0x1FF0`; assert the probe also ends below the first loader table it must not
  overlap (K table at `$1200`, per-slot routines end at `$1200`).

## P1. Reproducibility and the session sheet
- docs/np_launch11_hw_session_sheet.md still names SHA `dd40e286...`; the flashed image is `dfe2ab40...`. Regenerate it.
- hw_observations.json has stale or conflicting entries: the `np11_preflash_signoff` block says `flashed: false` and
  expects T2 `$14` or `$18`; an older block says T2 expected `$10`; probe_gen.py and build_launch_matrix.py headers still
  describe a T1-T5 probe at `$6000`. Clean these so a later reader gets one story.
- Eight titles are still `state_divergence` against FCEUX in cvt (Mega Man, Metroid, Punch Out, Battle Chess, Captain
  Tsubasa II, Indiana Jones, Ninja Gaiden, Dragon Warrior) and nine are `warn`. State for each whether the divergence is
  explained (RNG/timing) or open, and whether the earlier P0 item 1 (frame comparison with a reference) is closed.

- main (3e4b2de6, 16:03) has no TM1, TV1 or TC in probe_gen.py and no `0A20`-region probe copy for them; the 12-test
  probe you described is not in the repository. Commit it and the builder inputs, tag the commit, and record the bin
  SHA-256 in the commit message. Three different hashes have now been called np_launch11 (654f1a07..., the sheet's
  08956225..., your dfe2ab40...). Regenerate the session sheet from the final build; its step 1 checks the SHA.
- The sheet's "Board fact (corrected)" paragraph states the window is backed and that SMB3 uses it heavily. Rewrite it as
  measured / unmeasured. The expected-results table needs the new verdict classes and the count codes.
- Use on-screen row numbers only. Your list gives "menu title 34, menu record 33"; the user picks by the on-screen
  title.
- Replace "T2 should be `$14` or `$18`; `$10` contradicts SMB3" by the classifier outcomes and what each implies for the
  library rows.

## P1. Rows and run order for the single flash session

Order: P1, P2, Bomberman A/B/F/G/C (control), the six known-good library titles, then every other library row, then
Fairy's Treasure E. Record for each row: boots / colours / sound / controls / crash. For every library row that fails,
the loader beacons ($80 entry, $A0 after clear, $C0 after copies) are the only localisation; enable them for ALL rows in
this diagnostic image (a build flag, off for the release image) so a black screen separates into "loader never ran",
"died after the copies" and "died in the game". Say in the sheet that the release image differs by exactly that flag.

## Report
For each item: before/after, evidence labels, any refuted model, the final bin SHA-256, and the commit that contains the
source. Do not call np_launch11 ready until the P0 items are green and the bin is reproducible from a tagged commit.
