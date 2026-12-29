# FROZEN_MODEL — the single VT18 board model

One machine model, named `vt18-240`. Oracle: `QSS_RetroGamer_stock_rom.bin`
(SHA-256 `69981acb218a87f1d8586002c754dd29554bf6e454107af3784ac382a6853f08`).
The image is never edited. Every behaviour below is a fixed constant or a
fixed rule; no profile, CLI flag, environment switch, or per-title path
selects it.

Evidence labels:

- **A9-PRINTED** — from `docs/VT18 Data Sheet RevisionA9 _ENG.pdf`,
  page text at `research/evidence/menus/campaign5/lane_4/pdf_text/pNN.txt`.
- **IMAGE-PROVEN** — all 240 titles run correctly under it and the
  alternative breaks or perturbs the set (cite the discriminating titles).
- **UNDETERMINED-BY-IMAGE** — the set cannot tell variants apart; the A9
  text is followed and the item stays listed here.
- **INFERENCE** — derived from the A9 text plus an independent software
  model (FCEUX/NESdev) but neither printed nor image-discriminated; the
  item stays in section 3.

## 1. Frozen hardware configuration

| item | value | evidence |
|---|---|---|
| flash | 16 MiB, structural load check (size + menu region), not a SHA pin | board layout; original SHA kept only as a test fixture |
| XRESINIP | 0 on this board; cvt implements both straps (`--xresinip 0|1`) | IMAGE-PROVEN: the console boots the QSS menu, and cvt reproduces that only at X0; the X1 strap boots the separate FT image at `$100000-$17FFFF` (`research/evidence/ae_w3`) |
| XF5OR6 | 0, 262 lines (NTSC) | IMAGE-PROVEN: titles run at 262 |
| XJOYSELB / XJOYSEL | 0 / 0 | IMAGE-PROVEN: 240-menu report; menu poll |
| `$411C.D0` IRQVS | ignore (ROM vectors) | IMAGE-PROVEN (U4): RAM vectors are zero |
| CPU cycle model | documented (taken branch 3/4, indexed page cross +1) | A9-PRINTED |
| IRQ latency | immediate | IMAGE-PROVEN (T4/G5): 6502 latency gives 0 menu IRQs (frozen 67) and changes 9/18 IRQ-title hashes |
| ISA | VT18 6502 matrix; illegal opcode = stop. Eleven tabled encodings are not in the A9 printed table (p54-p59): `1A` INA, `3A` DEA, `34` BIT zp,X, `89` BIT #imm (A9 p58 note 1 describes the immediate-mode semantics but prints no table row), `92` STA (zp), `DA` PHX, `E2` two-byte NOP, and `13`/`5F`/`93`/`FB` as silent one-byte NOPs (length inferred from continuation coherence) | A9-PRINTED for the printed table; the eleven are UNDETERMINED-BY-IMAGE (A9-silent; `3A` executes in all 240 strict-3600 titles, `E2` in 104 VIOLENT only; the rest are tabled on firmware observation and do not execute in the strict run) |
| CPU core flavour | A9 prints no core lineage, so cvt mixes lineages: `JMP (abs)` (`$6C`) keeps the NMOS page-wrap (high byte fetched from the next page when the pointer's low byte is `$FF`); `JMP (abs,X)` (`$7C`) reads both bytes at the same address (65C02-style); the tabled set additionally carries CMOS encodings (`BIT #imm`, `JMP (abs,X)` and the eleven non-A9 rows above) | A9-SILENT: p57 prints the `JMP (Oper,X)` row but no core lineage or wrap semantics; UNDETERMINED-BY-IMAGE — no 240 title executes `$7C`, and the `$6C` wrap case (pointer low byte `$FF`) is not verified in the image, so neither is image-tested (`../research/evidence/followup/cvt_a9_review_2026-12-05.md`, finding 8) |
| opcode scramble | `swap45`/`cheertone` selected by `$411C`; only the image-proven values `$05` (swap45 off), `$07`/`$47` (swap45 on) and `$C5` (cheertone on) are modelled; other values keep the mode and raise a one-shot warning | IMAGE-PROVEN for `$05/$07/$C5`; `$47` is D1-set like `$07` (the audio-patch boot fault, `research/evidence/frozen_model/AUDIO_THEME_PCM.md`); the `$87` duplicate rule was withdrawn (2026-12-06) |
| RAM capacity | 4 KiB at `$0000-$0FFF` | A9-PRINTED p.4 |
| RAM upper mirror | the image read 101 distinct addresses in `$1000-$1FFF` and wrote none; the implementation maps with `address & 0x0FFF`, but aliasing was not variant-tested | UNDETERMINED-BY-IMAGE |
| RAM power-on fill | emulator initializes RAM to zero | UNDETERMINED-BY-IMAGE |
| `$6000-$7FFF` | SRAM present, writes store; unbacked reads open bus | IMAGE-PROVEN (U7) |
| external RAM width | 16-bit unavailable | IMAGE-PROVEN |
| internal video RAM | 2 KiB; IVRCH makes it vector and character RAM both, so CHR addresses alias `$0000-$07FF` | A9-PRINTED p.2/p.23/p.26; 240 non-regression IMAGE-PROVEN |
| external video memory | flash by default; `$2018.D2:D0` VRWB=0 selects the flash path, a nonzero VRWB selects the cartridge's 8 KiB writable CHR window in Type 1 addressing | A9-PRINTED p.39/p.41; the 240 image only ever writes VRWB=0 (IMAGE-PROVEN); the exact RAM strap is UNDETERMINED-BY-IMAGE |
| video reset | emulator resets modeled video state to zero | UNDETERMINED-BY-IMAGE (reset values are not printed by A9) |
| palette layout | A9 64-entry layout | A9-PRINTED p.19 |
| palette RGB values | FCEUX 2.6.5 default palette, captured empirically and used by the CVT renderer | UNDETERMINED-BY-IMAGE (not encoded in the 240 image); custom titles now match FCEUX screenshots |

## 2. Decisions taken from the image

| id | behaviour | decision | discriminating titles | label |
|---|---|---|---|---|
| U2a | `$2002.D7` | live VSYN/blanking bit; a read does **not** clear D7 | wait loops across the set; 128 TACTFUL MONKEY depends on it | A9-PRINTED p.38 |
| U2b | NMI retrigger | internal `vblank_latch_` set at scanline 241, cleared by a `$2002` read and at pre-render; `$2000` enable inside VSYN retriggers only while the latch is set | 13 BOAT RACE, 40 GOODHAND (fix); 12/97/225 improve | IMAGE-PROVEN |
| U2c | `$2002.D6` priority indicator | evaluated even when `$2001` has display off; the `$2001` enable and left-clip gates apply only while display is on | 248 CHINESE CHECKERS (sole discriminator; single-title evidence) | IMAGE-PROVEN |
| U2d | `$2002` read sampling point | D7 is sampled on the instruction's final bus cycle (`LDA`/`BIT` absolute: opcode start + 4 CPU cycles = +12 dots at 1.8 MHz), not at opcode start | 128 TACTFUL MONKEY (static without; live maze with); 30 titles shift capture phase, all visually reviewed | IMAGE-PROVEN |
| U12 | `$2000.D7` NMI polarity | firmware polarity: D7=1 enables, despite A9 p.37 "0 enable" | 240 menu + every title | IMAGE-PROVEN |
| U1 | scanline IRQ assertion | historical line-start; A12-rise remains unproven | 18 IRQ titles: steady-state split lines identical under the A12-rise verifier; first frame differs on 6 (round31 W1, no oracle) | UNDETERMINED-BY-IMAGE |
| U9a | BG pixel 0 | draws `$3F00` | 16 titles changed by design | A9-PRINTED p.7/p.19 |
| U9b | sprite priority | lowest-index opaque sprite wins (NES-lineage inference) | none; byte-identical on 235 titles | UNDETERMINED-BY-IMAGE |
| U14 | XOP1/XOP2 envelope | constant volume = `xWI/15` (A9 rule applied to both generators) | no title discriminates | A9-PRINTED p.43 |
| U14b | channel-C waveform / noise period table | full-scale 1/2-duty square and `111860/(BF+1)` noise with NES LFSR taps; A9 prints no waveform selector or noise formula | none; no audio oracle in the image set | UNDETERMINED-BY-IMAGE |
| U14c | duty order | `$4000.D7:D6` indexed directly as 1/8, 1/2, 1/4, 3/4 (verified from the p.43 page image) | no title discriminates | A9-PRINTED p.43 |
| U14d | note start | `$4015` bit 0->1 starts the note (envelope and `xSL` from that write); `$4003/$4007/$400B/$400F` also retriggers for NES-lineage players | no title discriminates | A9-PRINTED p.45 + NES lineage |
| U10 | OAM DMA cycle cost | 0 CPU cycles at the `$4014` transfer point | 68 titles change with a 513-cycle charge: IDs 000, 008, 009, 012, 017, 022, 025, 029, 034, 037, 042, 045, 046, 052, 056, 064, 065, 069, 073, 074, 077, 087, 090, 095, 098, 099, 102, 107, 109, 116, 122, 126, 127, 129, 130, 135, 136, 148, 149, 157, 160, 163, 167, 185, 194, 201, 207, 220, 221, 224, 225, 232, 242, 244, 250, 251, 255, 256, 258, 263, 264, 265, 266, 268, 271, 273, 274, 276 (`U10_OAM_DMA.json` has names) | IMAGE-PROVEN |
| U13 | `$410E/$410F/$412B/$412C` I/O + UIO decode | not installed; reads open bus. Enabling either optional model faults 087 SPACE BASE | 087 SPACE BASE | IMAGE-PROVEN |
| U15 | CPU clock | 1.8 MHz by default; `$411C.D7=1` selects 5 MHz. Five titles select it at runtime; forcing 5 MHz globally leaves 198 PATHWAY static on its title screen | 240/241/249/253/257 select 5 MHz; 198 PATHWAY rejects the global override | A9-PRINTED p.32 |
| U6 | undefined opcodes | stop and report (illegal-opcode diagnostic with last 16 PCs) | crash triage | A9-PRINTED |
| U5 | scramble scope | every opcode fetch, no operand/data transform; `$411C` values `$05/$07/$C5` as above | menu boot; 240-title `$411C` census | IMAGE-PROVEN |
| U16 | internal CHR extent | character fetches alias the shared 2 KiB video RAM (`address & 0x07FF`); there is no separate 8 KiB internal store | 240/240 and the six-capture digest are unchanged; no 240 title sets `$4105.D5` at launch | A9-PRINTED p.2/p.23/p.26 |
| U17 | `$2018` VRWB | in Type 1 (non-extension) addressing, VRWB=0 is the read-only flash path and a nonzero VRWB selects the cartridge's 8 KiB writable CHR window | 240 image writes `$2018` only as `$00/$10/.../$70` (VRWB=0); the ten custom CHR-RAM titles use VRWB=1 and match their FCEUX references | A9-PRINTED p.41 (bank meaning); custom IMAGE-PROVEN; RAM strap UNDETERMINED-BY-IMAGE |

## 2b. Register envelope (O1-O3)

`baseline/original_envelope.json` is the register envelope measured from the
240-title strict-3600 run.  It records, for every address in `$4000-$41FF`,
whether the original image reads and/or writes it, and for `$4100-$411F`,
`$4030`, `$4031` and `$4035` the exact set of written values.

- **O1**: a custom run is inside the envelope only if every access is a
  read/write the original performs and, for value-tracked registers, writes
  a value the original writes.
- **O2**: a cvt change is accepted only when the original run is 240/240
  good, 0 faults, 0 flags and the capture digest equals
  `baseline/CURRENT_DIGEST`.  A capture-moving commit must update
  `CURRENT_DIGEST` and `full240_strict_3600.json` in the same commit.
- **O3**: behavior the original never exercises is UNDETERMINED.  cvt warns
  (open bus plus a one-shot model warning) rather than guessing.

`cvt_survey --envelope FILE` reports `{address, kind, value, first_pc,
first_frame, count}` per title in `meta.txt`; the survey driver copies it to
`report.json`/`report.md`.  `--strict-envelope` fails on violations not in
`baseline/custom_envelope_exceptions.json`, where each exception names a
value, reason and source.  `cvt_strict_digest` reruns the original survey and
checks both the digest and zero original-envelope violations;
`cvt_custom_envelope` runs the 30-title custom image with the exception list.

## 3. Behaviours the image does not exercise

A custom ROM that touches any of these is **higher risk** on the real
board. They are modelled but not proven by the 240 image.  The diagnostic
recorder (`MachineBus::features()`, emitted as `features` by
`cvt_survey`) never changes behaviour; `tools/bench/feature_coverage.py`
compares a custom run with the 240 union. The expanded 240-title record is
`research/evidence/frozen_model/exercised_set.json`.

### Coverage table

"Modelled" means cvt implements a rule; "240" and "custom" are the bus
features the deterministic surveys actually exercise
(`features/full240_features.json`, `features/custom29_outside.json`).

| feature | modelled | 240 image | custom ROM |
|---|---|---|---|
| CPU ISA: A9 matrix + 11 non-A9 rows | yes | yes (`3A` 235/240, `E2` one title) | yes |
| PPU `$2000-$2007` | yes | read `$2000-$2003/$2005/$2007`; write `$2000-$2007` | also reads `$2004/$2006` |
| `$2005/$2006` shared latch, `$2007` increment | yes | yes | yes |
| `$2006` nametable-origin alias (AD10/11, XRC/AD12) | yes | yes | yes |
| `$2010` BKEXTEN/V16BEN/BG16/SP16 | yes | `$00` and `$C6` | `$00` and `$C6` |
| `$2011` bits | only D3 EVRAMEN / D0 EVA12S | never written | never written |
| `$2012-$2017` video banks | yes | yes | yes |
| `$2018` VA20:18, `$201A` VB0S | yes | `$2018` `$00/$10/$20/$30/$40/$60`; `$201A` `$00/$2E/$8E/$9E/$B6/$C6` | yes |
| `$4100-$410B` program/video banks | yes | yes | yes |
| `$410F` I/O port 2/3 | no (open bus + warning) | written (boot and FRONTLINE warnings) | written |
| `$411D-$411F` ADC/voice | no (open bus + warning) | never | never |
| `$4020-$402F` XOP2 | yes | never (`$4025` absent) | `$4025` (Metal Gear) |
| `$4030/$4031/$4035` PCM | partial; PCML UNDETERMINED | `$4030` in 094 STRONG P-JCC; `$4034` DMA yes | all 30 write `$4030` |
| `$6000-$7FFF` external RAM | yes | yes | yes |
| 16-colour BG/sprites | yes | yes (`$2010=$C6`) | yes |
| 16-pixel sprite, V16BEN=0 | yes (INFERENCE) | not exercised | not exercised |
| V16BEN=1 byte-interleaved | yes | yes (16-colour) | yes (16-colour) |
| LCD/enlarge, RS232, SPI, ADC, CON/UIO | no (U13) | never | never |

- Open-bus latch on program fetches: a trial updated `open_bus_` on every
  `$8000-$FFFF` read so `LDA $411C` would return the `$41` operand byte.
  The original image's TOY FACTORY then read `$4004-$4020` from `$A36D`
  after reading the latch, and the original envelope gained violations.
  Reverted: the latch is a data-read latch only.  Whether real silicon
  drives operand/opcode fetches onto the open-bus latch is
  **UNDETERMINED-BY-IMAGE**.
- XOP2 voice, PCM/DWS DMA, `$4118` 16-bit extensions.
- LCD/enlarge modes, RS232, SPI, CON/UIO pins, ADC.  The `$410E/$410F/$412B/$412C` block is deliberately left unmodelled (U13).
- `$2010.D6` V16BEN (A9 p21/p22/p39, implemented 2026-12-05): 0 =
  sequential planes (the 8-row plane groups are contiguous), 1 =
  byte-interleaved (even/odd bytes within each 16-byte half). Applies to
  all character data: 4-colour and 16-colour BG, 4-colour and 16-colour
  sprites, and 16-pixel sprites. The image only exercises 4-colour with
  V16BEN=0 (238 titles, `$2010=$00`) and 16-colour with V16BEN=1 (256 PONG
  PONG and 270 FRONTLINE GALLOP, `$2010=0xC6`); the two unexercised
  combinations (16-colour V16BEN=0, 4-colour V16BEN=1) remain
  UNDETERMINED-BY-IMAGE. The strict-240 digest is unchanged by the
  implementation (`1d5ee0d1…`).
- `$2006` AD1:0 (A9 p.38): the first row and p.8 Table A1 make
  `AD4:0 = HCOOR5:1`, while p.38's second label row prints `AD1:0` as
  `VCOOR2:1`, a duplicate of the `VCOOR2:1` already carried by `AD6:5`.
  Modelled as `HCOOR2:1`; the strict-240 digest is unchanged
  (`1d5ee0d1…`). `UNDETERMINED-BY-IMAGE`.
- 16-pixel (16x8 / 16x16) 4-colour sprites with `$2010.D6` V16BEN=0: the
  240 image does not exercise this path (no title sets `$2010.D2 + .D0`
  with V16BEN=0).  INFERENCE from the NESdev VT02+ layout: the left
  8-pixel half uses planes 0/1 (`va34=0`) and the right half planes 2/3
  (`va34=1`), with the two bit planes at row and row+8; the column half
  does not shift the byte offset.  The strict-240 digest is unchanged
  because the path is not exercised; `temporal_renderer_test` covers the
  synthetic-CHR case.
- `--volume` clipping: the shared stereo mix returns the number of
  samples clamped after the output-level scale; `cvt --volume` reports it
  as `audio: N clipped samples`.  Diagnostic only, no machine state.
- A9 p51 note 6 (BKEXTEN colour set): the note says the background
  colour set is disabled and `(BG4,BG3)` fixed `00` under BKEXTEN.  The
  240 image contradicts the colour-set clause: PONG PONG (`$2010=$C6`)
  renders a per-letter rainbow only when the attribute colour set is
  applied, and forcing the set to 0 regressed it.  The finding is
  **withdrawn**; note 6 is A9-PRINTED but unmodelled
  (IMAGE-CONTRADICTED).  Note 6's 10-bit character-vector clause is
  modelled through the attribute bits in EVA11/EVA10.
- `$2011` bits other than D3 EVRAMEN and D0 EVA12S (A9 p40): the image
  never writes `$2011` (no `$2011` in the 240 write histogram), so all
  bits stay at their zero reset value. Unmodelled: D7 COLOR (VT03 colour
  palette DMA error modification), D6 SPBACK (1.5x sprite/BG enlarge —
  part of the unmodelled LCD/enlarge block above), D5:D4 VLS1:VLS0 (LCD
  line count 240/160/120/80), D2 PIX2EN (B/W 2-colour mode), D1 VDAEN
  (composited video DA enable). `../research/evidence/followup/cvt_a9_review_2026-12-05.md`, finding 6.
- PCML (PCM 4081/4096 length) is read from `$4030.D5` per the p42 register
  map and the p44 field list. A9 p51 note 11.1 claims `$4015(D5)` and also
  calls that bit "the scan line counter interrupt flag"; the p45 `$4015`
  map defines only D4..D0, and the image writes `$4015=$FF` 34,627 times
  (D5=1) while the `$4017`-based scanline-IRQ model (U1, line-start) is
  IMAGE-PROVEN by the 18 IRQ titles, so the note-11.1 claim is treated as a
  datasheet error.  094 STRONG P-JCC is the only strict-240 title whose
  `io_write` set contains `$4030`; the survey's write-value histogram does
  not cover `$4030`, so the written D5 value is not recorded and PCML is
  **UNDETERMINED-BY-IMAGE**.  Proposed hardware test: with a known PCM
  stream, compare the transfer length for PCML=0/1 (4096 vs 4081 bytes),
  and write the D5 bit through `$4030` and through `$4015` separately to
  see which one controls the length.
- `$4034` DMA lengths other than the 256-byte sprite mode the image uses.
  The OAM transfer itself is IMAGE-PROVEN to cost 0 CPU cycles (U10).
- IRQVS RAM vectors (`$411C.D0=1`).
- Writes to flash space and aliasing beyond 16 MiB.  The `$2018` VRWB
  writable-window path is modelled (U17), but the 240 image never selects
  it; a cartridge's actual RAM strap is not visible to the oracle.
- External `$6000-$7FFF` RAM width and 16-bit mode.
- Clock IRQ (`$4017.D6` / `$4015.D6`) combinations beyond the image's use.

## 4. Known remaining defects (tracked separately)

- None in the 240-in-1 image within the 3600-frame strict baseline. The
  2026-12-04 deep scan (probe 10800, section 6) runs 241 BATTLE PLAN past
  that baseline and it faults at frame 4350 on `$4B`, which is not in cvt's
  opcode table. Traced 2026-12-05: the fault is **real, not a desync**.
  At the fault `$411C=$C5` (D7 CPU5M and D6 set), so the opcode fetch uses
  the cheertone transform; the raw byte at `$F9B9` is `$8D`, and
  cheertone(`$8D`) = `$4B`. Only opcode bytes are transformed (operands are
  raw), and the preceding stream decodes coherently (`ADC #$C3` at `$F9B7`
  after the sound-register block at `$FC9C-$FCAF`). The VT18 firmware really
  executes `$4B`. Its semantics are UNDETERMINED-BY-IMAGE: A9 prints no
  `$4B` row, and the 3600-frame oracle never reaches this code, so the
  A9-printed "illegal opcode = stop" rule stands (NMOS ALR and 65C02 NOP
  both leave the continuation hitting further unsupported encodings).
  `../research/evidence/followup/cvt_a9_review_2026-12-05.md`, finding 1. 136 COBRA OF SKY is
  input-dependent, not a rendering defect: the generic survey probe leaves it
  in a demo state, while an in-game START reaches the UTMOST WARFARE title and
  shooter gameplay (`research/evidence/frozen_model/defects/136_cobra_of_sky/`).
- Custom ROMs: the current 30-title image runs 30/30 without a fault,
  including 029 PUNCH OUT, 037 NINJA GAIDEN and 038 DRAGON WARRIOR.
  The eight CHR-RAM titles use the `$2018` VRWB
  writable CHR window and match their FCEUX references at the sampled
  frames; the FCEUX palette replacement changes every frame's RGB values but
  no machine behaviour.  Contra's VRC status bar, HUD icons and player are
  fixed (see below), and Bomberman's persistent sprite-off screen is fixed by
  a two-byte ROM patch to its sprite-0 wait-for-clear handshake.  Mighty
  Final Fight's gameplay playfield is fixed by disabling its A12-starved
  MMC3 split; only the bottom HUD font row remains different.  SMB3 and
  Batman Flash carry ROM-side IRQ guards.  See
  `research/evidence/frozen_model/CHR_RAM_VRWB.md`,
  `research/evidence/frozen_model/PHASE4_CUSTOM.md`,
  `research/evidence/frozen_model/PALETTE_FCEUX.md`,
  `research/evidence/frozen_model/AUDIO_THEME_PCM.md`,
  `research/evidence/frozen_model/AUDIO_A9.md`,
  `research/evidence/frozen_model/CONTRA_VRC_TIMING.md`,
  `research/evidence/frozen_model/PRESENTATION_INPUT.md` and
  `research/evidence/frozen_model/CUSTOM_BATTLE_CHESS_INDIANA.md`.  The causal review of
  the seven original-image defects is in `T3_KNOWN_DEFECT_REVIEW.md`.

### Round 39 Frontline investigation (2026-12-05)

Round 39 (`research/evidence/round39/report.md` section 9) captured
FRONTLINE GALLOP (270) at absolute frame 1183 (survey-relative 927) and
recorded:

- A9 p.38 assigns `$2005` D4:D3 to HCOOR2:1 and `$2006` AD4:2 to HCOOR5:3;
  the then-current CVT decode used `$2006` AD1:0 for horizontal coarse
  bits, and Round 39 changed the model accordingly.
- A9 p.38 also labels AD6:5 as VCOOR2:1, duplicating the AD1:0 labels;
  Round 39 kept that ambiguity unresolved.
- The change did not alter any Frontline screenshot, so the rendering
  failure remained open.

**Superseded 2026-12-06.**  Step 1 reverted the AD1:0 change: the p.38
first row and p.8 Table A1 give `AD4:0 = HCOOR5:1`, and the second label
row's VCOOR2:1 repeats AD6:5 (UNDETERMINED-BY-IMAGE; see section 3).  Step
3 (`research/evidence/followup/step3_frontline_1183.md`) reproduced frame
1183 exactly: the background decode matches the BMP at 99.933% (the
residual is the two partial-line `$2006` split lines), the `$2007` write
replay matches VRAM byte-for-byte, and the VA24:18 composition matches
A9 Tables A3-A6.  The four model warnings are boot-time `$410F/$412D`
I/O writes.  The frame is a legitimate mid-fade palette state, so the
FCEUX screenshots are not same-state references; the garble remains
UNDETERMINED-BY-IMAGE with no provably wrong value.

### Round 40 FRONTLINE page gate (2026-12-06)

Round 40 traced the Round-39 "garble" to the background page select rather
than a decode fault:

- The game's NMI handler (`$FC28` -> `$FD32`) writes the MMC3 mirroring
  register `$A000` from RAM `$051A` every frame, and `$2000` from RAM
  `$043B`.  For FRONTLINE `$A000=1` (`$4106=1`, vertical arrangement) and
  `$2000=$92` (VCOOR6=1), so the model displayed internal page 1.
- The game fills page 0 with the complete map and clears page 1 to tile
  `$00`; the blank band is page 1, not a bad tile decode.  Page 0 renders
  the complete jungle.
- A9 p.37 ties the page bit to `$2000.D2` (V W SEQ): HCOOR6 (D0) for the
  horizontal sequence, VCOOR6 (D1) for vertical.

The image shows two page conventions.  The `$201A` VB0S selector-1 titles
(F22, VANGUARD, FRONTLINE GALLOP) keep the complete map on page 0 and need
HCOOR6; the VB0S 4/5/6 titles keep content on page 1 and must keep VCOOR6.
The renderer now uses HCOOR6 only for VB0S-selector-1 titles with
`$2000.D2=0`, and VCOOR6 otherwise.  LABEL: UNDETERMINED-BY-IMAGE for the
gate (A9 does not document a VB0S page gate); the page content is
IMAGE-PROVEN, and the gate was accepted because it changes only the three
selector-1 titles and fixes FRONTLINE without touching the other 237.

Strict-240 effect: 240/240 launch, 0 faults, strict oracle 240/240.  The
digest changes from `0a36d3d4…` to `1d5ee0d1…`; only F22, VANGUARD and
FRONTLINE change (their other captures and the other 237 titles are
bit-identical).  FRONTLINE nonblack at rel 1200/2400/3600 rises 0.32 ->
0.76.  See `research/evidence/followup/step6_frontline_page_gate.md`.

## 5. Regression baseline

The single source of the current digest is
`research/evidence/frozen_model/baseline/CURRENT_DIGEST`.  A commit that
moves any capture must update `CURRENT_DIGEST` and
`baseline/full240_strict_3600.json` in the same commit.  The CTest target
`cvt_strict_digest` reruns the original-240 survey and prints the titles and
captures that moved when the digest does not match.

- `ctest --test-dir cvt/build`: 25/25 tests pass.
- Model-surface gate: `python3 tools/bench/check_model_surface.py` reports
  clean (34 CVT source/bench files); see
  `research/evidence/frozen_model/T2_SURFACE_AUDIT.md`.
- Full survey: `cvt_survey --probe 3600 --captures
  100,300,600,1200,2400,3600`; 240/240 launch, 0 faults, strict oracle
  240/240.
- Six-capture guard-rail digest (SHA-256 over `id\trel\thash\n` lines in
  `full240.tsv` manifest order, with the id zero-padded to three digits,
  i.e. `"%03d\t%d\t%s\n"`):
  `1d5ee0d12a06573f71ea4f32ef7fc2270588d3923fbaf9c9a8a5383519bb48c3`
  (Round 40 VB0S page gate; before it,
  `0a36d3d4cec5dc7f5764158668409daa55f8d478a44022d959594f6b14d9d324`;
  previous palette, same method:
  `d2676ce70687b459cbec88171971c833fbfd90da30e83acfa96509eeb616e50d`;
  earlier model:
  `01c2e9270d22a1e6186e33fb67c737b9b475e525bfc8ceea552619807a26813f`).
  The 2026-12-02 change replaces the standard RGB table with the captured
  FCEUX 2.6.5 palette, so every rendered frame changes while the machine
  behaviour, 240/240 launch result and zero-fault count are unchanged.
  The manifest order is ascending id and is part of the method; sorting the
  same lines lexicographically yields
  `46ec2952b4864301879a80ca0ee269d260f8962bb064e5c4ac845e5378ec58ad`,
  which is **not** the recorded digest.
- The 2026-12-03 XOP1 conformance change (A9 duty order, `$4015` note
  start, pitch-bend ceiling) and the menu-theme stream fix leave the same
  digest unchanged: 240/240, 0 faults,
  `0a36d3d4cec5dc7f5764158668409daa55f8d478a44022d959594f6b14d9d324`.
  See `AUDIO_A9.md`.
- The 2026-12-04 Contra VRC deferred-apply change is confined to the
  VRC2b shim and leaves the same digest unchanged: 240/240, 0 faults,
  `0a36d3d4cec5dc7f5764158668409daa55f8d478a44022d959594f6b14d9d324`.
  The custom survey was unchanged except Contra at that commit; every other
  title's captures and final PC are bit-identical.  See
  `CONTRA_VRC_TIMING.md`.
- The 2026-12-05 review pass (`../research/evidence/followup/cvt_a9_review_2026-12-05.md`) implements
  finding 5 (`$2010.D6` V16BEN selects the sequential vs byte-interleaved
  row-plane layout in the BG and sprite pattern fetches, p21/p22/p39) and
  removes the `dma_block_stop_` dead flag.  Both exercised layout
  combinations (4-colour V16BEN=0, 16-colour V16BEN=1) keep their previous
  byte layout, so the same digest is unchanged: 240/240, 0 faults,
  `0a36d3d4cec5dc7f5764158668409daa55f8d478a44022d959594f6b14d9d324`.
  The PONG PONG (256) title-screen garble from the finding-4 mis-fix is
  reverted to the image-correct `color_set` behaviour and verified against
  the user reference; findings 1, 6, 7 and 8 were resolved by analysis and
  documentation with no model change (see that review's §7).
- Per-title hashes and strict-oracle records:
  `research/evidence/frozen_model/baseline/full240_strict_3600.json`.
  Generated frame captures/contact sheets were removed during project cleanup.
- The post-instrumentation rerun again measured 240/240 good, zero flags, and
  1,440/1,440 identical per-title capture hashes; the image SHA-256 remains
  `69981acb218a87f1d8586002c754dd29554bf6e454107af3784ac382a6853f08`.
- Seeded power-on tests (RAM, VRAM, OAM, palette) at two seeds are summarized
  in `research/evidence/frozen_model/power_on_seeds.json`: original 240/240
  outputs match zero-fill captures.  The recorded custom seed run covers the
  earlier 29-title image, with early capture differences only in Maniac
  Mansion and SMB3; the current 30-title image is covered by the unseeded
  30/30 survey and the `CHR_RAM_VRWB.md` comparison.

## 6. Custom-image consequences (Phase 4)

The custom loader no longer writes `$0F7C-$0F7F`; the fixed model cannot
be switched per title.  The current `custom_16mb.bin` (SHA-256
`af41ef454e7db6127298622a550112ff755acabb8b6c3b718e64dad9738f15c1`)
exposes 30 list descriptors.  The menu and loader order are 1:1
alphabetical, rows 0-29 are all reachable (five full pages), and each visible row is given a private id in the 240-270 block so
its page-$36 descriptor points at a valid 12-byte record.  The
`$03FE`/`$03F9` loader-state traces verify the row mapping; the earlier
"scrambled mapping" claim is retracted.  The older deep-assessment contact
sheets that showed Alien 3 in many rows were the pre-fix loader mapping; the
current image launches distinct titles and their final PCs match the intended
catalog entries.

Contra's VRC status-bar split and CHR windows are fixed by deferring the
composite rebuild to the last write of the game's 16-nibble bank burst and
recomputing the whole set there.  The shim core is kept at its previous
346-byte size so the loader's per-title copy cost, and therefore every other
title's boot phase, is unchanged.  The status bar, HUD icons and player are
pixel-exact against FCEUX at the sampled frames; only a few playfield sprite
pixels differ by animation phase.  The write log, composite sets and residual
are in `CONTRA_VRC_TIMING.md`.  Punch-Out was MMC2 (a CHR bank switch on PPU tile
`$FD`/`$FE`, which A9 cannot express).  The custom image now builds it from
the `MTPO_original_to_MTPO_MMC3v1.1` IPS patch on the Japan/USA rev-0 ROM:
mapper 4, 256 KiB CHR, CPU-banked, so it runs on the VT18 with no emulator
change and its title, NEW/CONTINUE and ring match FCEUX.

Bomberman's persistent "TIME 0 / LEFT 2, field drawn, no sprites" screen was
not a pause or a missing CHR/OAM load.  The NMI spin at CPU `$C17C` waits for
sprite-0 D6 to clear after the hit; `$2001` stays `$0E` (sprites off) and the
stage-start routine that sets `$0D.D4` is never reached.  A two-byte ROM
patch at PRG offset `$017E` (`F0 F9` -> `EA EA`) falls through after the hit,
restores `$2001=$1E`/sprites, matches FCEUX at frame 5400 within player
animation phase, and survives a 20,000-frame run.  The image differs from the
previous build only at those two bytes; strict 240 and the custom survey are
unchanged except Bomberman's own captures.  See `PRESENTATION_INPUT.md`.

The 2026-12-04 deep scan runs probe 10800 with ten captures per title over
both images (`out/contact_sheet_custom_30.png`,
`out/contact_sheet_original_240.png`).  It reaches beyond the 3600-frame
strict baseline: original title 241 BATTLE PLAN faults at frame 4350 on an
unsupported VT18 opcode at `$F9B9`, while the 3600 strict baseline remains
240/240.  Mighty Final Fight's bottom HUD font row is the remaining custom
rendering difference; Rampage matches FCEUX's scene and HUD, with only
sprite/score phase differences under the generic probe.

Battle Chess and Indiana Jones and the Last Crusade replace The Punisher in
the active catalogue.  Their MMC1/UxROM writes are patched through the same
RAM shims as the other titles; Battle Chess matches FCEUX pixel-for-pixel at
a 250-frame title capture, and Indiana Jones matches the same scene geometry
with only a few rows of scroll-phase difference at 1400/3200.  The final
FCEUX-derived palette changes every custom frame's RGB values; no machine
behaviour changed.  The menu theme's broken-noise symptom was a ROM-side
PCMBEN conflict with the menu's `$411C=$05` scramble window; a second write
of `$47` now preserves the PCM bank (see `AUDIO_THEME_PCM.md`).  Interactive
`cvt` requests vsync and paces presentation to the desktop refresh divisor
(60 Hz on 60/120 Hz panels, otherwise 60.0988 Hz) so a 60.0988 Hz stream does
not lose a frame every ~10 s; keyboard state is tracked from key events and
cleared on focus loss so a lost key-up cannot leave Start held.  Bomberman's
"missing sprites" screen was the NMI's sprite-0 wait-for-clear spin at CPU
`$C17C`; a two-byte ROM patch falls through after the hit and restores the
sprite layer.  See `PRESENTATION_INPUT.md`.

The current 3600-frame survey launches 30/30 and runs 30/30 without a fault
or automated tag.  The eight CHR-RAM titles (the six remaining originals plus
Battle Chess and Indiana Jones) use the `$2018` VRWB writable CHR window; their
captures match the corresponding FCEUX standalone references apart from the
documented scroll/palette phase.  Mighty Final Fight now boots the correct
title and renders the gameplay playfield pixel-exact against FCEUX after the
split patch; only the bottom HUD font row remains different.  Chip 'n Dale 2 and Mega Man have only been verified
through their picker by the generic probe.  Punch-Out (MMC3 conversion)
reaches frame 4076 without a fault and renders its title and ring correctly.
Two late crashes were VT18 scanline-timer versus MMC3-A12 mismatches during
rendering-off windows, and both are fixed by ROM-side guards in the custom
image (the emulator is unchanged): SMB3's split handler is gated on its bank
shadow, and Batman Flash's restart path disables the timer before clearing
zero page.  See `research/evidence/frozen_model/PHASE4_CUSTOM.md`.
`MachineBus::model_warning_count()` and `MachineBus::features()` are
diagnostic-only counters; `cvt_survey` records them as `model_warnings`
and `features`, and `tools/bench/feature_coverage.py` compares a custom
run with the 240-title union.

## 7. Review documents (Phase 4 closure)

- `T3_KNOWN_DEFECT_REVIEW.md` — causal review of the seven former
  known-defect titles against the current U2d baseline.
- `T4_UNKNOWN_DISCRIMINATION.md` — what the 240 image can and cannot
  discriminate among the remaining alternatives.
- `T5_FINAL_REPORT.md` — final model/evidence/regression summary.
