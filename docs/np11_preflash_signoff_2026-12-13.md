# np_launch11 pre-flash sign-off: what is still open (2026-12-13)

> **SUPERSEDED (2026-12-14, slot0 regression):** current candidate is
> `custom_rom/np_launch11.bin` `d79e78bfde2edcdf1dd9b7c5d63ebb5625f5dbd315c6d548de3ac325041f39d2` (np9 re-base), release `bb7640be423709b804455cf7cabc7140c93612fa82159cd71aab597a423e1b12`.
> See `docs/np_launch11_hw_session_sheet.md` and the `np11_slot0_*` docs.


> **SUPERSEDED (2026-12-13 late):** this document describes an earlier
> np_launch11 build. The single candidate is now
> `custom_rom/np_launch11.bin` SHA-256
> `bed3a20cc50593022841b060da1da60c486a4fc601ef85c75de1dc178eece080`
> with two probe rows and the count/gap T2 classifier. See
> `docs/np_launch11_hw_session_sheet.md` and
> `research/evidence/hw_observations.json` (`np_launch11_probe_fixes_2026_12_13`)
> for the current story. The T2 `$10/$12/$14/$18` size codes below are obsolete.


Reviewed: docs/zero_flash_hardening_findings_2026-12-12.md (np_launch11 `08956225...`, not flashed).
The calibration work, the page-3 fix, the independent verifier and the SRAM probe are solid. These items
are why the current gates still cannot support "ready to flash".

**Correction 2 (2026-12-13, after the SMB3 evidence): `$6000-$7FFF` is backed.**  A9 calls it the
**Extension RAM area**; it is not the on-chip 4K at `$0000-$0FFF` (T1), but the hardware evidence says the area
is real: the probe itself executes from `$6100`, and SMB3 works while using `$6000-$7FFF` heavily (143k reads /
92k writes in 3,600 frames).  The earlier "unbacked/absent" verdict was wrong.  The A9 internal program SRAM is
4 KiB, so the likely map is **4 KiB mirrored twice across the 8 KiB window**; a board with an 8 KiB SRAM would
show 8 KiB.  T2 is therefore a **size/mirror map**, not an absence test:

    $18 = 8 KiB, $14 = 4 KiB, $12 = 2 KiB, $10 = no RAM / fail.

The expected hardware result is `$14` (on-chip 4K mirror) or `$18` (8K SRAM); `$10` would contradict the
probe/SMB3 evidence.  `--sram=4k` and `--sram=8k` are the meaningful cvt gates; `--sram=none` is refuted by
SMB3 and is not the board model.

**Menu fix (2026-12-13):** the EXP/DIAG title strings were at `$06B000`, outside the menu's title-text
window, so those rows rendered blank.  The pool moved to `$068900` (same 8K bank as the stock
`$068700` strings).  All 37 rows now render: EXP prefixes and BOMBERMAN A-G/P titles are visible.

**Short titles (2026-12-13):** `RVRCTYRANSOM` (record 31),
`CPTN TUBASA` (35) and `DRAGONWARRIOR` (38) replace the long names that
overflowed the 16-column field.  The menu font is uppercase, so the source
strings are uppercase; `RVRCTYRANSOM` is the 13-character fit for the
`25 ` prefix.  `RIVERCITYRANSOM`/mixed case would overflow or render as
garbage.

**menu3.png integration (2026-12-13):** the wider board/panel art is now the
menu background.  The list is centred in the panel at six rows starting at
`LIST_ROW=8` (`y=64`) / `LIST_COL=8` (`x=64`), moved up from the old y=72.
The font background pixels are recoloured from code 0 to code 5 so the title
area matches the central box colour (the old olive rectangle is gone).  The
stock list renderer is still a 16-column field (number prefix + title), so
full titles are clipped; the record pointers are rewritten to the full-title
pool so no first letter is lost.  Expanding the field beyond 16 columns
requires a separate menu-renderer/buffer patch.  A larger font is not
possible without shrinking the character count; the current 8x16 font is
the best fit for the 200-pixel panel.

## P0: must fix before sign-off

1. Correctness is measured by colour count, not by comparison with a reference.
   - The sweep table shows frame-300 colour counts. "Unchanged" means unchanged from cvt's previous output.
   - Bionic Commando is 1 colour (black) in EVERY column including `def`. Default cvt has the writable
     CHR window (T6a passes `$0A` by default), so "CHR-RAM-limited" cannot explain a black default frame.
     Maniac Mansion, River City Ransom and Ninja Gaiden are also 1 colour at frame 300.
   - CHR_RAM_VRWB.md recorded Bionic readable at frames 500/1100/1800 (before MMC1 moved to the aperture path).
   - Task: rerun the FCEUX reference comparison (custom_rom/artifacts/deep_gameplay_assessment/fceux/,
     captures 250/500/900/1400/2200/3200/3500) for all 29 titles on np_launch11. Also diff np_launch11 against
     np_launch9-under-cvt for every MMC1/UxROM/CNROM/VRC title to prove the aperture move did not regress any
     title. A title is "pass" only if its frames match the reference or the difference is explained.
2. hw_contract_check PASS is vacuous for the custom blob. Per the findings doc it does not find the blob at the
   old np_launch3 offset and compares the stock-style stub instead. Update it to the np_launch11 loader layout and
   re-run before calling anything signed off.

## P1: should fix

3. NMI timing metric is broken. "Unterminated" NMIs exceed the frame count (Metroid 999, Contra GS 865,
   Castlevania 822, Battle Chess 755 in 600 frames), so it is not counting one NMI per frame. Completed NMI
   maxima for the shim-free controls are already 2,256-2,385 against a 2,387 budget, so the figure says nothing
   about margin. Replace it with: shim cycles executed inside NMI per frame, and NMI duration with the shim
   versus the same title on the pre-aperture build.
4. Cut shim cost instead of only measuring it. MMC1 costs 555 cycles per call because every register write
   re-applies CHR and PRG (apply_control calls both). Cache the last value of each MMC1 register and the
   last-written VT18 window values; skip identical writes; let a CHR-register write touch only CHR windows and a
   PRG-register write only the PRG windows. Games that rewrite MMC1 registers every frame will drop to tens of
   cycles. Re-measure.
5. Probe v2 additions (keep T1, T2 map, T6a/T6b):
   - TS: run the REAL shims from RAM at their real addresses (UxROM, MMC1 PRG+CHR, CNROM, VRC) with state init
     as the loader does, call with known inputs, read per-page and per-CHR-tile markers. One pitch per family.
     This tests the shim path on silicon without depending on CHR-RAM or any game.
   - TW2: runtime aperture write executed from RAM, then marker read. Drop TW1/TW3 (direct writes): no shim
     uses them any more.
   - Make the decode unambiguous: pitch AND beep count per result, a pre-registered table of expected pitches
     for each hypothesis, and a script (tools/decode_probe_wav.py) that turns the recorded wav into T-codes.
     The np_launch9 decode was amplitude-only and ambiguous.
6. Hardware session sheet (docs/np_launch11_hw_session_sheet.md): row order, what to record (audio + video),
   expected result per row per hypothesis, and the rollback image (np_launch9, known good launcher). One flash
   should also exercise the untested library rows (6, 8, 9, 11-16, 18, 20-25, 29).

## P2: improve the evidence

7. The skew sweep uses "frame hash moved", which also moves for any animation phase change, so DIFF does not
   mean fragile. Use raster-event drift (sprite-0 and IRQ split line/dot) and fault/hang under skew. SMB3 works
   on silicon yet shows DIFF at +-5 percent, which is a calibration point for how much cvt timing error is
   tolerated.
8. The RAM watch covers scripted input only (3,600 frames). Say so in the report; it is not proof for full play.
9. Verifier limits: it trusts the declared patch ranges and skips CHR identity for the VRC composite title.
   Note them in the sign-off.

## Report
For each item: before/after, evidence labels, any refuted gate. Do not flash-sign np_launch11 until items 1 and 2
are green.

## Results added 2026-12-13

### P0 item 1: reference comparison and np_launch9 diff

The FCEUX reference frames at 250/500/900/1400/2200/3200/3500 were compared
for the 25 titles that already had references, plus new FCEUX PNG captures
for the four missing ones (Battle Chess, Indiana Jones, Ninja Gaiden,
Dragon Warrior).  Metric: mean absolute RGB difference and fraction of
pixels changed by >16; the FCEUX palette is the built-in fallback, so small
RGB differences are expected.

The sign-off's "Bionic 1 colour in every column" was based on frame 300 only.
The seven-frame run gives Bionic 7/11/8 colours at 250/500/900 and 1 colour at
1400/2200, then 8/8; the 1-colour frames are transitions, not a permanent
black default.

Near-reference (mean < 2, or one isolated title/menu transition):

- Alien 3, Batman, Castlevania, Bionic Commando, Metal Gear, Tetris,
  Rampage, Chip 'n Dale 2, River City Ransom, Super Mario Bros. 1,
  Nightshade, He-Man, Mighty Final Fight, Chessmaster (only frame 250).
- Bomberman, Excitebike, Lode Runner, Maniac Mansion, SMB3 have small
  (2-20) differences consistent with animation/input phase.

Real divergence (cannot be signed off from the reference alone):

| title | mean worst | first divergent frame | note |
|---|---|---|---|
| Contra GS | 3.1 (was 82) | 900 | **fixed**: direct CHR/mirror/control writes with aperture PRG restore `$4105`; FCEUX mean 0.3/0.8/23/1.7/0.3/1.4/3.1. |
| Mega Man | 140 | 1400 | both n9 and n11 diverge; CHR-RAM/bank path. |
| Metroid | 33 | 250/900 | CHR-RAM/SRAM path. |
| Punch Out | 120 | 900 | progression/title vs gameplay. |
| Battle Chess | 58 | 500 | CHR-RAM/SRAM path. |
| Solar Wars | 20 | 3500 | small but persistent CNROM/CHR difference. |
| Captain Tsubasa II | 70 | 3500 | late divergence. |
| Indiana Jones | 78 | 250 | CHR-RAM/SRAM path. |
| Ninja Gaiden | 53 | 500 | static screen mismatch. |
| Dragon Warrior | 111 | 500 | SRAM/battery path. |

**np_launch11 vs np_launch9-under-cvt.**  Castlevania, Metroid, Battle Chess,
Alien 3, Batman, Bomberman, SMB3 and SMB1 are pixel-identical.  Bionic differs
by at most 0.29 mean (a few pixels), Mega Man by 2.1 at one frame, Solar Wars
by <6.  **Contra GS is fixed.**  The aperture PRG selector write clobbered `$4105`
(the VRC COMR7/control register), and restoring it afterwards toggled D7
mid-frame, which produced the horizontal upper-half glitches.  The final fix
writes the aperture selector as `VRC_CTL | 6/7` (D7 and K preserved), so
`$4105` never leaves the VRC state and no restore is needed.  CHR windows,
mirroring, control and fallback stay direct (G3 only blocks `$4107-$410A`).
Contra now matches FCEUX at every sampled frame (mean 0.0-1.2).

### P0 item 1c: in-level FCEUX sweep after the Contra fix

`tools/custom_nes/compare_inlevel.py` runs the 29 titles at 250/500/900/1400/
2200/3200/3500 and compares each frame with the FCEUX reference.

- **PASS** (max mean < 5, changed < 5%): Batman, Castlevania, Bionic,
  Contra, Metal Gear, Tetris, Rampage, Chip 'n Dale 2, Nightshade,
  River City Ransom, SMB1, He-Man.
- **WARN** (isolated transition or <20 mean): Alien 3, Bomberman,
  Chessmaster (frame 250 only), Excitebike, Lode Runner, Maniac Mansion,
  SMB3, Mighty Final Fight, Solar Wars.
- **STATE_DIVERGENCE** (large per-frame difference but a different game
  state, not the Contra-style line glitch): Mega Man (title/attract at
  3200), Metroid (player/HUD state), Punch Out (title at 900), Battle Chess
  (board position), Captain Tsubasa II (dialogue/training), Indiana Jones
  (title/credits), Ninja Gaiden (name entry), Dragon Warrior (name entry).
- **FAULTY: none** in the sampled in-level frames after the Contra fix.  A
  separate 30-frame dense Contra sweep (600–3500) is clean; the D7-preserving
  aperture selector removed the upper-half horizontal lines.

The full table is in `research/evidence/hw_contract/inlevel_sweep.json`.
The STATE_DIVERGENCE set is the remaining progression work, not another
rendering glitch.

### P0 item 1b: external SRAM use (authoritative correction)

`--ext-ram-watch` over 3,600 frames recorded game-code accesses to
`$6000-$7FFF`:

| title | reads | writes |
|---|---|---|
| Bionic Commando | 0 | 8,192 |
| Chessmaster | 109,160 | 68,990 |
| Contra GS | 28 | 28 |
| Maniac Mansion | 476,883 | 174,301 |
| Mega Man | 20,048 | 0 |
| Metroid | 27,916 | 19,022 |
| Super Mario Bros. 3 | 142,757 | 92,249 |
| Dragon Warrior | 250,905 | 145,263 |

These are users of the **Extension RAM area**, which is real (SMB3 proves it).
The risk is not absence but **size/mirroring**: if the area is the on-chip
4 KiB mirrored twice, titles that expect 8 KiB unique storage can diverge.
cvt's 4K gate changes Metroid (7→4 colours) and faults Maniac Mansion; SMB3
is unchanged at 4K.  The hardware T2 map decides whether the board is 4K or
8K; the 8K users are only at risk if T2 reports 4K.

### P0 item 2: hw_contract_check

The custom launch blob moved to `$E7E1EB-$E7E2B4` (202 bytes, tail
`6C FC FF`).  `tools/hw_contract_check.py` now finds it and reports
`image tail: 6cfcff`; `VERDICT PASS`.  The extra-register list is
informational (`$2010`, `$2012-$2017`, `$4101-$4106`, `$411E`, all
stock-also where the stock launch writes them).  Item 2 is **green**.

### P1 item 3: NMI metric

The survey now records `nmi_shim_cycles` and per-frame `nmi_shim_max_frame_cycles`
in addition to the NMI duration.  With-shim (np_launch11) vs pre-aperture
(np_launch9):

| title | n9 NMI max | n11 NMI max | n9 shim-in-NMI/frame | n11 shim-in-NMI/frame |
|---|---|---|---|---|
| Contra GS | 1,797 | 2,313 | 1,155 | 1,671 |
| Metroid | 1,780 | 1,780 | 225 | 555 |
| Castlevania | 1,780 | 1,780 | 360 | 640 |
| Mega Man | 2,383 | 2,379 | 72 | 128 |
| Bionic/Battle Chess | 1,780 | 1,780 | 0 | 0 |

Vblank budget is 2,387 cycles.  Contra has only 74 cycles of margin after the
aperture VRC shim and is the only title whose NMI max moved materially.  This
is consistent with the reference regression above.

### P1 item 4: shim cost

The Contra garble was not a cache problem: the aperture PRG selector write
sets `$8000` (even), which forwards to `$4105` and clobbers the VRC COMR7
control bit.  The next CHR burst then used the wrong window half.  The fix is
to keep a `VRC_CTL` shadow at `$0F5C`, restore `$4105` after each aperture
PRG write, and keep the CHR windows, mirroring, control and fallback as
direct writes (G3 only blocks `$4107-$410A`).  Two shared-helper cache
experiments were tried and reverted; they did not fix the clobber and one
blacked Contra at frame 300.  The MMC1 cache/split suggestion is still open
for Bionic/Metroid/Battle Chess cost, but it is not needed for Contra.

### P1 item 5: probe and decode

- T2 is the extension-RAM map (`$18`/`$14`/`$12`/`$10`); SMB3/probe prove the
  area is backed.  cvt `--sram=8k` gives `$18`, `--sram=4k` gives `$14`.
- T6a/T6b are included and verified: T6a `$0A` default / `$0C` under
  `--no-external-chr-ram`; T6b `$0E`.
- **TW2 is in**: set high bank 7/group `$3F`, write aperture register 6 with
  `$3F`, read `$8800` and compare with the loader-page signature at `$E800`.
  cvt gives `$16` (pass)/`$18` (fail).
- **T3 is now a real banked-signature test**: the loader page holds a 16-byte
  signature at `$E800`; T3 sets high bank 7/group `$3F` and compares `$8800`.
  It no longer depends on a never-placed per-2MiB marker table.
- `tools/decode_probe_wav.py` exists and maps pitch to the pre-registered
  T-code table.  It is not validated on a cvt WAV because cvt's APU capture
  merges the short probe beeps into one sustained tone; the hardware WAV is
  the intended input.
- **TS is now in for UxROM.**  The probe row copies the real UxROM shim to
  `$0F60`; TS calls it with A=`$1F` (bank `$3E/$3F`), reads `$8800` at
  physical `$E7C800`, and compares the 16-byte signature.  cvt gives `$1A`
  pass / `$1C` fail.  MMC1/CNROM/VRC shim bodies are still not self-tested.
- `docs/np_launch11_hw_session_sheet.md` is written with row order, probe
  decode table, expected result per hypothesis and the np_launch9 rollback.

### P2 notes

- The skew sweep is frame-hash based; it moves for animation phase, so
  "DIFF" is a ranking, not a fragility proof.  SMB3 works on silicon and
  shows DIFF, which is the tolerance calibration point.
- The RAM/ext-RAM watch covers the scripted 3,600-frame input only.  It is
  not proof for full play.
- The independent verifier still trusts the declared patch ranges and skips
  CHR identity for the VRC composite title.

### Current sign-off state

- Item 2 green.
- Item 1 **not green**: Contra regression plus the no-SRAM-dependent rows.
- T2 corrected to the extension-RAM map (`$18`/`$14`/`$12`/`$10`); `$10` contradicts SMB3/probe.
- Candidate image: `custom_rom/np_launch11.bin`
  `08956225d432a2d08268361801c2ddc79701e189928caca6acfc1c637b1d3682`,
  not flashed.
