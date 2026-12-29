# np_launch11 hardware session sheet (2026-12-16, Addendum 2 B1–B5)

Diagnostic image: `custom_rom/np_launch11.bin` (`--beacons`)  
SHA-256: `95197d62ec444fde97986d7b86da4939cf6bc1c493ae84192e16517c4404d166`
Built, gated, **flashed via the Pi on 2026-12-16**, and readback-verified
(two full `gb_dump` readbacks match this SHA-256; a third transient dump
differed in 2 bytes at `$A1FF38-$A1FF39`). **Hardware results arrived
2026-12-16 and are recorded below and in**
`docs/cvt_memif_addendum3_results_2026-12-16.md` /
`research/evidence/hw_observations.json`. The diagnostic image is historical;
the fixed Addendum 3 candidate is `custom_rom/np_launch12.bin` (unflashed).
Rollback: `custom_rom/np_launch9.bin` (`fefcfd0b…`)

**Status:** Keeps the 2026-12-16 below-`$0800` layout (slot `$03FE`, params
`$03F0-$03FF`, launch/variant blobs `$0300`, page 3 preserved, per-title shim
code/state below `$0800`, loader dispatch vector `$03EA/$03EB`, template bytes
in flash page `$E00000`). Adds the Addendum 2 loader-resident diagnostics
B3/B4 and probe-context T1b, and emits B1/B2 on **all** rows (including P1/P2)
with pitches that do not collide with the probe pitches. The diagnostic B3
test deliberately writes/reads upper-page sentinels (`$08CE-$0FCE`) and
`$03FC`; the non-beacon release build omits B3/B4/B1/B2. Chip 'n Dale 2's
201-byte code block remains in fixed-bank ROM padding with state low
`$01A0-$01A4`. See `docs/cvt_memif_low_ram_layout_2026-12-16.md`,
`docs/cvt_memif_predictions_2026-12-16.md` (pre-registered B1–B5 patterns and
decoder table), and `docs/np9_np11_whole_image_diff_2026-12-16.md`.

## Hardware result for 95197d62 (Addendum 3, FFT-decoded count-coded audio)

- **P1 BOARD PROBE MEM:** T1 **FAIL**, T2 **class 4 real writable RAM / 8K**,
  T1b **FAIL**, T6a **FAIL**, T6b **FAIL**, T3 **PASS**, T4 **PASS**,
  T5 **FAIL**, alive and finished OK.  These are count-coded FFT results;
  T1/T5 first-failing indices are unavailable in this old build and are now
  reported by the fixed probe.
- **Context-mirror2k is falsified:** it predicted B5 (T1b) PASS; hardware
  gave FAIL.  Static `mirror2k` remains only the conservative pre-flash gate
  model (INFERENCE, not proven).  The old np9 T1/T2/T3 volume-coded RMS
  decode is **decode-unreliable** (withdrawn).
- **Loader beeps:** stage beacons and the first B3 baseline tone were
  audible; **B1/B2/B4 and the B3 page slots were silent** because
  `b_play`/`ext_tone` wrote `$4003` before enabling `$4015`.  The beep
  order is fixed in `np_launch12` and checked by the loader test; the old
  B3 page map is uninformative.
- **P2 BOARD PROBE SHIM:** audio was unreliable/looping.  B3 sentinel writes
  at `$08CE-$0FCE` overwrote bytes inside the obsolete high-RAM P2 template
  (`$0ACE`, `$0CCE`, `$0DCE`, `$0ECE`); P2 is invalid for this image.
  `np_launch12` retargets P2 to a disjoint low-RAM bundle (`$0400-$05F1`)
  with a build-time disjointness assertion.  `np_launch12` also uses
  count-coded tones only: B1/B2 and all P1/P2 results are count-coded, and
  B3/B4 now emit 1 tone = pass / 2 tones = fail at constant full volume
  (no loudness encoding).
- **Game results:** NROM/MMC3 Alien 3, Batman, Bomberman, Super Mario 1 and
  Super Mario 3 work; all Bomberman controls (A/B/C/F/G) work; Solar Wars
  (CNROM) works.  Tetris and Dragon Warrior black; Chip 'n Dale 2 garbled;
  Contra GS garbled; all eight EXP CHR-RAM titles (Battle Chess, Bionic
  Commando, Castlevania, Indiana Jones, Maniac Mansion, Mega Man, Metal Gear,
  Metroid) garbled/black; Fairy's Treasure E blip/flash/black.
  Other library rows were not reported this run.
- **Reading rules below are retained as the Addendum 2 pre-registered table
  but the B1/B2/B3-page/B4 expectations for this image were defeated by the
  beep-order defect; do not retro-fit the model from them.**

## What this image is

- Menu code, screen art, stock stub and launch/descriptor pointer tables are
  **byte-identical to np_launch9** over the whole image (verified;
  `docs/np9_np11_whole_image_diff_2026-12-16.md`).
- Library rows 0–28 keep np9 descriptors, dispatch tables and per-game config
  routines; only 11 library record title pointers changed for short/EXP
  titles. New diagnostic records/titles, low-RAM np9 launch layout, P1/P2
  probes (P1 now includes T1b), T2 classifier/size, mapper fixes and short
  titles remain.
- It is **not** the menu3 art; menu3-only cursor/icon/renderer patches are
  absent (`tools/custom_nes/launch_contract_gate.py` PASS).
- New in Addendum 2: B3 sentinel/alias map, B4 loader-region flash checksum,
  B5 P1 T1b after the T2 register plate. See `docs/cvt_memif_predictions_2026-12-16.md`.

See `docs/np_launch11_hw_session_sheet.md` history in git and the P0 docs:
`np11_slot0_dataflow_2026-12-14.md`, `np11_slot0_cvt_regression_2026-12-14.md`,
`np11_t4_t5_validation_2026-12-14.md`, and `docs/np11_restore_np9_slotflow_2026-12-15.md`
(corrected: `e6c58c13` was not an exact np9 flow restoration and is UNTESTED).

## Board facts / corrections (Addendum 2)

- **WITHDRAWN (Addendum 3):** the old np9 T1/T2/T3 probe used volume-coded
  RMS and is **decode-unreliable**; T1 PASS is NOT strong alias evidence.
  95197d62 count-coded T1 FAIL/T1b FAIL shows `$0800-$0FFF` is unusable as
  independent launch RAM; `mirror2k` is the conservative pre-flash gate
  model (INFERENCE).
- **HW-OBSERVED:** np9 T2 and T3 failed on hardware and were never
  re-measured; record them as **fail, unresolved**. Old T3 was a direct
  flash-read-through-the-console check (`$E800` through `$4100`), so
  flash-read integrity at console speed is open, not cleared. B4 addresses
  this directly with two loud/silent checksum beeps.
- **IMAGE-PROVEN:** page `$08` is stock-proven (all 256 bytes written, 69
  addresses read); `1dd2cd8b` stored its slot/params in `$08C0-$08CF`.
- **KNOWN-CAUSE:** np9 shim-row failures are an image-side shim-translation
  bug, not independent RAM-decode evidence.
- **CORRECTED:** A9 p.10 `$4105&0x80` exchange note is under Video Memory
  Bank Mapping (PPU pattern-table half swap), not CPU-RAM decode; see
  `docs/cvt_memif_inventory_2026-12-15.md`.
- **FALSIFIED (95197d62):** context-dependent decode predicted T1b/B5 PASS
  but hardware gave T1b FAIL.  static `mirror2k` is the conservative gate
  model (INFERENCE).

## Probe rows and loader beep protocol (all rows)

**All rows, including P1/P2 (slots 35/36), now emit loader beacons B1–B4.**
Pitch is selected by `$4002` low byte with `$4003=0`; loud = `$4000=$BF`,
silent/fail = `$4000=$20` (A9 constant-volume bit IW=1 + volume 15). Fixed
order from loader entry:

1. **B1** — immediately after `LDA $0207 / STA $03FE`, before any clear:
   `$4002=$5C` (~1203 Hz); **1 tone if slot == 0, 2 tones if nonzero**.
2. Stage/clear/copy phase (existing stage beacons `$4002=0/$4003=2`,
   ~218 Hz; ignore their pitch in beacon decoding).
3. **B3** — sentinel/alias map: writes `$A5^page` to `$08CE-$0FCE` and
   `$A6` to `$03FC`, reads all nine immediately (baseline), runs the real
   clears/copies, reads again. Plays **9 fixed slots** at `$4002=$38`
   (~1963 Hz) in order `[baseline, $08, $09, $0A, $0B, $0C, $0D, $0E, $0F]`;
   each slot is **loud = pass/survived, silent = fail**. Slot cadence is
   ~80 ms (about 50 ms tone + 30 ms gap); use the B4 first tone time as the
   anchor: B3 slot 0 starts ~0.75 s before the first B4 tone, so
   `slot = round((t - (t_B4first - 0.75)) / 0.08)` (accept ±0.025 s). A page
   bit is loud iff that page's sentinel **and** `$03FC=$A6` survived.
4. **B4** — flash integrity at console speed: 8-bit sum+XOR over
   `$E000-$E83F` then `$E840-$F24F`, compared with constants baked at
   `$F2F0`. Plays **2 tones** at `$4002=$2C` (~2486 Hz): first = region 1,
   second = region 2; loud = checksum match, silent = mismatch.
5. **B2** — after all clears/copies, before dispatch: `$4002=$46`
   (~1576 Hz); **1 tone if dispatch slot `$03FE` == 0, 2 tones if nonzero**.
6. Dispatch:
   - **P1 (`BOARD PROBE MEM`, record 29/slot 35):** long marker (~502 Hz),
     short gap, N short tones (~805 Hz), long gap; N=1 pass, N=2 fail, T2
     class 1..5; T2 class 4 is followed by a size group (1=8K, 2=4K, 3=2K,
     4=other). P1 test order is **T1, T2, T1b, T6a, T6b, T3, T4, T5**; T1b
     (Addendum 2 B5) runs **after T2's register plate** and is reported with
     the same test-marker/short-tone protocol. Alive marker ~650 Hz +1 short;
     finished marker ~1007 Hz +2 shorts.
   - **P2 (`BOARD PROBE SHIM`, record 30/slot 36):** TW2/TS/TM1/TV1/TC with
     the same alive/finished markers.
   - Library/other diagnostic rows: three stage beacons (where audible) and
     B1–B4 before the game starts; game audio follows.

B1/B2 are **count-coded**, not loud/silent-coded. On a known nonzero-slot row
a healthy loader gives B1=2, B2=2. (Addendum §5 shorthand: "B1 silent"
means the single-tone slot-0 outcome; "B2 silent" means B2=1, slot lost at
dispatch.)

Use the on-screen title as authority. P1 = `BOARD PROBE MEM` (record 29),
P2 = `BOARD PROBE SHIM` (record 30); np9 menu has 6 rows/page, so P1 is page
5 row 6 and P2 page 6 row 1 if pages are 1-based. Other diagnostic rows:
Bomberman A/B/F/G/C and Fairy's Treasure E.

Decode:

```sh
tools/decode_probe_wav.py p1.wav --probe-json custom_rom/np_launch11.probe.json --probe P1
tools/decode_probe_wav.py p2.wav --probe-json custom_rom/np_launch11.probe.json --probe P2
```

`decode_probe_wav.py` anchors on the alive marker, ignores pre-roll beacon
tones, classifies probe tones by pitch/global scale, and reports T1b among
the P1 tests. Decode B1–B4 separately from the pre-roll: identify tones near
1203/1576/1963/2486 Hz; count B1 and B2 repetitions; read B3 at the 9-slot
grid; count B4 (must be 2 unless a region failed). Record from before START
until the P1 finished marker (P1 now takes ~35–40 s in CVT with full probes;
do not stop at 15 s).

The real `research/*.wav` recordings are Alien game audio (no probe); the
Bomberman clip is the three loader beeps.

## Reading the result (fixed rules)

1. **B1 = 1 tone on a known nonzero-slot row** (slot already 0 at loader
   entry): data-side or menu-copy/descriptor fault; stop RAM-alias theories
   (unless B4 is also silent).
2. **B1 = 2, B2 = 1, B3 shows dead upper pages**: alias in the loader's
   context; B3 gives the page map; place surviving state in pages B3 marks
   alive (current layout keeps all game launch state below `$0800`).
3. **B1 = 2, B2 = 1, B3 all loud (`LLLLLLLLL`)**: slot is lost by something
   else in the loader (page-3 clear, K-byte step, code size/order): bisect
   those.
4. **B4 silent** (either region): flash-read integrity at console speed;
   stop software changes and check the read path/device. Region 1 is loader
   main `$E000-$E83F`; region 2 is `$E840-$F24F`.
5. **B5 differs from B3**: context-dependent decode survives; compare the
   B3 page map (loader/menu context) with P1 T1b (after T2 register plate)
   and T1. E.g. `B3=LSSSLSSSS` + `B5=PASS` is the predicted context-mirror2k
   signature; `LSSSLSSSS` + `B5=FAIL` is static mirror2k.
6. **All loud and B1/B2 healthy, game still wrong**: fault is after
   dispatch (or game-payload/shim/data-side), not the loader slot clear.
7. Use the pattern→hypothesis decoder table in
   `docs/cvt_memif_predictions_2026-12-16.md` for all B3/B5 combinations.
8. Pre-registered predictions for this exact image are in
   `docs/cvt_memif_predictions_2026-12-16.md`; do not edit them after a
   hardware result — add the result to the observation table/matrix instead.

## What to test first

1. **One nonzero-slot library row + P1:** record WAVs; confirm B1=2, B2=2,
   B3/B4 pattern, then P1 T1/T2/T1b/T6a/T6b/T3/T4/T5. P1 expected under
   full4k: B3=`LLLLLLLLL`, B4=`LL`, T1 PASS, T1b PASS (T5 remains a known
   CVT fail/UNVALIDATED; T2 class4+size).
2. **Launch identity:** press START on Batman, Contra GS, Metroid, Tetris,
   SMB3; each must start its own title. If any still starts Alien, use the
   B1–B5 pattern above before changing anything.
3. **P2:** record full WAV (~until finished); expected TW2/TS/TM1/TV1/TC per
   CVT/hardware history.
4. **Bomberman controls and Fairy's Treasure E**, then the known-good library
   titles, then every other row, recording page/title/boots/colours/sound/
   controls/crash.

## Probe shape coverage

The probe JSON carries `probe_shapes` with included/excluded T4/T5 shapes.
T4 puts the 8 stock-proven shapes first, then custom shapes (16 total; 23
excluded). T5 puts the known-good library and diagnostic rows first (16
total; 15 excluded). The old 2-stock-case cap is removed.

## Gates (CVT-MEASURED, this exact image)

- `verify_bin_independent.py custom_rom/np_launch11.bin`: PASS, 37 rows,
  layout JSON sha `95197d62…`.
- launch identity: 37/37 default and 37/37 `--ram-decode mirror2k`;
  `--ram-decode context-mirror2k` is 36/37 because the P2 probe-only legacy
  high-RAM template is incompatible with the mixed decode (P1/game rows
  behave; see predictions doc).
- `launch_slot_alias_gate.py`: full4k 37/37, mirror2k 37/37; legacy 1dd2cd8b
  under mirror2k 36/37 mismatch as expected.
- `launch_contract_gate.py`: PASS.
- 29-title survey: 29/29 `menu_ok`, 0 faults at 3600 frames under default
  and `--ram-decode mirror2k`; `mirror1k` still faults at menu boot (CPU `$7`)
  and is a degenerate model only.
- Footprint: the non-beacon release build keeps all loader/shim/state writes
  below `$0800`; the **diagnostic** candidate deliberately writes/reads
  `$08CE-$0FCE` and `$03FC` for B3 on every row (that is the test), and its
  residual game-payload high-RAM reads are pre-existing stock-title accesses.
- Full CTest suite was run for this change (see commit message/test log).
- **Flashed/readback-verified 2026-12-16** via `raspi.local`: 23 sectors
  erased, 24 programmed (1,421,477 words), 104 unchanged; `gb_write` verified
  each programmed sector. Many sectors had volatile DYB protection set, so
  the flash run cleared DYB bits first (sector 3 otherwise refused erase).
  Matching readbacks: `~/GB_SW/np11_add2_dump_a.bin` and
  `~/GB_SW/np11_add2_dump_c.bin` (SHA-256 `95197d62…`); a second dump
  (`np11_add2_dump_b.bin`) had a transient 2-byte read mismatch. Gameplay/
  probe result pending; do not edit predictions after a result arrives.

## Go / no-go

- Green launch: non-Alien rows start their own titles.
- Green probe: alive/finished detected; T2 class 4 + size; T1b PASS under
  full4k; P2 all pass.
- Roll back to np_launch9 on any boot/menu regression.
