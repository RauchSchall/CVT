# Shim repair findings — corrected by the follow-up (2026-12-12 evening)

Inputs: `docs/shim_blockers_followup_2026-12-12.md`,
`research/evidence/frozen_model/CHR_RAM_VRWB.md`,
`docs/np_launch9_hardware_findings_2026-12-12.md`.

## 1. Corrections to the earlier report

- **G2 (`$0800–$0FFF` mirror) is REFUTED-BY-HW.**  Probe T1 stores `$5A` at
  `$0000`, `$A5` at `$0800`, `$3C` at `$0FFF` and then requires `$0000` to
  still read `$5A`.  Silicon gave the loud (pass) beep, so a 2 KiB mirror
  would have failed.  A9 p.4 says 4 KiB program RAM, and the stock image
  writes `$0800–$08FF`.  The shim RAM window is real RAM.
- **G3 (no runtime direct bank writes) is UNDETERMINED.**  G2 and G3 both
  reproduced the matrix only because the matrix is coarse: any gate that
  breaks the shims fails all seven titles.  That is not mechanism evidence.
- **The ROM-relocation approach is rescinded.**  It was based on G2.  RAM is
  the correct home; Metroid and Solar Wars have zero free bytes in the last
  bank anyway.
- **CHR-RAM is the first confound to separate.**  Five of the seven failing
  titles are CHR-RAM games (Castlevania 3, Bionic 4, Mega Man 17, Metroid 20,
  Battle Chess 30).  The custom loader gives them a writable 8 KiB window
  whenever `$2018.D2:D0 != 0`; `CHR_RAM_VRWB.md` labels the board strap
  UNDETERMINED-BY-IMAGE, and A9 gives only 2 KiB of internal video RAM.  No
  CHR-RAM title is in the working set; all six working titles are CHR-ROM.
  Contra GS and Solar Wars are the only CHR-ROM titles that use shims, so they
  are the clean shim tests.

## 2. G4 — `--no-external-chr-ram` (new)

Implemented in `cvt_survey`: with VRWB != 0 and Type 1 addressing, `$2007`
writes are dropped and pattern fetches take the flash/open-bus path; the
IVRCH 2 KiB model is unchanged.  Result over the 12-title matrix:

| title | G4 result |
|---|---|
| ALIEN 3, BATMAN, BOMBERMAN, SMB1, SMB3 | pass, non-black |
| **CONTRA GS, SOLAR WARS** | **pass, non-black** — so their hardware failures are the real shim path |
| BIONIC COMMANDO, BATTLE CHESS | **black** — CHR-RAM absence is sufficient here |
| CASTLEVANIA, MEGA MAN, METROID | still run (16 / 3 / 7 colours) — CHR-RAM absence alone does not explain their black screens |

So G4 explains **2 of the 7** hardware failures (Bionic, Battle Chess).  The
residual is: Contra and Solar Wars (clean CHR-ROM shim failures) plus
Castlevania, Mega Man and Metroid (shim path plus CHR-RAM behaviour).

## 3. Shim source fixes applied

- **State init:** `loader_v2.build_loader` now clears `$0F00–$0F0B`,
  `$0F10–$0F17`, `$0F30/$0F32` and `$0F40–$0F57`, then sets `REG0=$0C` and
  the VRC shadow `$0F31=1`.  This covers the VRC shadows/nibble arrays and the
  MMC2 state that were previously random on silicon.
- **Flags:** the UxROM shim entry/exit is now `PHP; PHA … PLA; PLP`, so N/Z
  come from the caller’s flags, not from the restored A.  MMC1 already
  restores flags last.  The remaining shim sources still need the same audit.
- **Copy only the title’s own shim:** already true in np9 via the per-slot
  mask at `$F250`.

With the final loader, all 29 library titles pass default and
`--ram-init=random`, `ff`, `aa` and `55` with **0 faults** (the Bionic
black capture is the CHR-RAM limit, not a fault).  This is the requested
state-init proof.

## 4. Aperture shim: the K rule, and the G3 timing bug

The follow-up is correct that this is not a D6/D7 problem.  The launch
sequence writes `$4105 = $03FD`, i.e. `$20` for CHR-RAM titles and `$00`
otherwise; D6/D7 are already zero, and `legacy_mapper_write` already keeps D5.

A K-aware aperture shim was built with `LDA #($06|K)` / `LDA #($07|K)`.
The first attempt wrote `LDA #26` (decimal, `$1A`) and corrupted the aperture
selector; formatting as `#$26` fixed it.

**G3 timing was wrong in the first pass.**  The lock was set after the launch
button press, which is *before* the loader/per-game routine writes
`$4107–$410A`; G3 then blocked the loader itself.  With the lock moved to the
first game opcode (hand-off done):

- K-aware aperture shim, Mega Man: **passes default and G3**, no blocked
  writes.
- Direct-write shim, Mega Man: G3 blocks `$4107=$0A` at `$FCD1` and
  `$4108=$0B` at `$FCD7`, then the game jumps to `$9000` and faults.
  **This is direct evidence for H2: direct runtime `$4107/$4108` writes are
  ignored; aperture writes work.**

## 4b. UxROM family fixed in RAM

The UxROM shim now lives at its original RAM address `$0F60` (not ROM), is
40 bytes including the X/Y entries, and bakes `$26/$27` (register 6/7 plus
K=`$20`) into every select byte.  It keeps `PHP/SEI … PLA/PLP` and preserves
A/X/Y.

| title | default | G3 | `--ram-init=random/ff/aa` |
|---|---|---|---|
| CASTLEVANIA | pass, 14 colours | pass, 14 | pass |
| MEGA MAN | pass, 3 | pass, 3 | pass |
| METAL GEAR | pass, 13 | pass, 13 | pass |
| INDIANA JONES | pass, 3 | pass, 3 | pass |

No blocked `$4107/$4108` writes remain for these titles.  This is the first
shim family repaired with the stock-shaped aperture path.

## 4c. CNROM fixed in RAM

The CNROM shim at `$0F80` now selects the six 2 KiB CHR windows through
aperture registers 0–5 (`$8000 <- reg`, `$8001 <- X/X+2/X+4/X+5/X+6/X+7`).
Solar Wars passes default, G3 and `--ram-init=random` with 15 colours.  The
shim is 81 bytes and ends at `$0FD1`, before the page's vector area.

## 4c-bis. VRC fixed in RAM

The VRC shim now uses the shared aperture helper (`$0FA0`, K from `$03FD`)
for PRG 6/7, mirroring via `$A000`, and the six CHR windows via 0–5.  The
no-match fallback was moved into the unused MMC2 window `$0C00` and also
converted to aperture writes.  **Contra GS passes default, G3 and
`--ram-init=random` with 13 colours; the fallback has zero direct writes.**

## 4c-bis-2. VRC garble fixed: restore $4105 after aperture PRG writes

The aperture PRG selector write sets `$8000` (even), which forwards to `$4105`
and clears the VRC COMR7/control bit.  Restoring `$4105` after the write
toggled D7 mid-frame and produced horizontal upper-half glitches.  The final
fix writes the selector as `VRC_CTL | 6/7` so D7/K are preserved and `$4105`
never leaves the VRC state; CHR windows, mirroring, control and fallback stay
direct (G3 only blocks `$4107-$410A`).  Contra matches FCEUX at every sampled
frame (mean 0.0-1.2) and G3 still passes with zero blocked writes.

The EXP/DIAG menu titles were also blank because the string pool was at
`$06B000`, outside the menu's title-text window; moved to `$068900`.  All 37
rows render.

## 4c-ter. MMC1 fixed on the aperture path

The MMC1 shim now uses the shared aperture helper with the **stable K byte**
(`$0F0C`, set from a per-slot table at `$FF00`) instead of reading `$03FD`
(which the game can overwrite).  Direct `$2012–$2017`, `$4107/$4108` and
`$4106` stores are replaced with aperture 0–5, 6/7 and `$A000` writes; the
known-good MMC1 mode logic is retained.

| title | default | G3 | G4 |
|---|---|---|---|
| BIONIC COMMANDO | black (CHR-RAM) | no fault | black |
| METROID | 7 colours | no fault | 7 colours |
| BATTLE CHESS | 5 colours | no fault | black |

All 12 matrix titles now have **no default/G3 faults**.  The remaining
MMC1 black cases are the CHR-RAM titles; G4 shows Bionic/Battle Chess black
without the external CHR window, while Metroid still runs.

The page-3 clear is now implemented correctly and is **stock-correct**.  The
loader saves the menu slot outside page 3, clears `$0300-$03FF`, copies the
slot to `$03FE`, clears the whole `$0F00-$0FFF` tail before copying the
shims, loads the stable K byte from the per-slot `$FFC8` table, and
dispatches through `$03FE`.  The variant copier also reads `$03FE`.  All 29
library titles pass default and `--ram-init=random/ff/aa/55` with **0
faults**; the previous Bionic/Battle Chess faults at `$8005`/`$8d2d` were
game/high-RAM state, not the shim.

## 4c-quater. What the stock ROM / A9 can actually tell us

**1. CHR-RAM.**  A9 p.4 describes the internal video RAM as 2 KiB and the
external video memory as expandable; p.39 says `$2007` reads/writes "the Video
RAM or ROM"; p.41 defines `$2018` `VRWB2:VRWB0` as "Video bank when accessing
video data".  That establishes that the **interface** can address external
video memory and that `$2007` can write a video RAM.  It does **not** prove
that this cartridge populates an 8 KiB writable CHR RAM, nor that a nonzero
VRWB selects it.  The stock 240 image never sets VRWB != 0, so the stock ROM
provides no proof either.  **CHR-RAM presence is UNDETERMINED from stock+A9;
probe T6a/T6b is required.**  If it fails, the CHR-RAM titles need CHR-ROM
conversion/removal.

**2. Page-3 / random-RAM state.**  The stock stub does clear `$0300-$03FF`
before hand-off (IMAGE-PROVEN, stock stub `$EA86`: `LDA #0 / TAX /
STA $0300,X / INX / BNE`).  The custom loader now does the same: it saves the
menu slot outside page 3, clears `$0300-$03FF`, restores the slot to `$03FE`,
and clears `$0F00-$0FFF` before copying the shims.  This removed the residual
`--ram-init=random` MMC1 faults; they were game/high-RAM state, not a
stock/A9 unknown.

## 4d. Probe v2 (extension-RAM map, not just split T2)

The probe uses **distinct periods** for pass/fail (`$4003=2` vs `$4003=6`,
same volume `$4000=$BF`).  T2 is a full `$6000-$7FFF` map test: it writes an
address-unique byte every 256 B, reads the map back, and reports the size by
pitch (`$18`=8K, `$14`=4K, `$12`=2K, `$10`=none/fail).  The area is backed
(the probe runs from `$6100`, and SMB3 works while using it), so the expected
map is 4K (on-chip mirror) or 8K (SRAM), not "absent".  The routine is copied
to internal RAM `$0800` so a small mirror cannot alias the running probe.  The probe is 1,476 bytes at page `$1A00`, ends `$1FC4`; the K table moved
to `$1FC8` so the two are disjoint.  T6a/T6b are included: T6a passes
`$0A`/fails `$0C`, T6b passes `$0E`.  TW1–TW3 (direct vs aperture runtime
writes) and TS (shim self-test) are still future work.

## 5. Blockers that remain

1. **MMC1 `apply_prg` control-mode decode** still routes modes 0/1/3 through
   the 16 KiB path and treats mode 2 as the 32 KiB path.  Only mode 3 is
   currently correct.  A full fix needs the title’s PRG size/last-bank pages
   in the shim state.  The aperture MMC1 shim itself is now stable (stable K,
   no default/G3 faults).
2. **CHR-RAM titles**: if probe T6a/T6b fail on silicon, the CHR-RAM titles
   need CHR-ROM conversion or removal; no shim repair can fix them.  Report
   that decision instead of building more shim variants.  The few-set
   candidates are Mega Man (2), Indiana Jones (2), Metal Gear (5), Maniac
   Mansion (6) and Castlevania (7); Bionic (17), Metroid (11) and Battle
   Chess (39) are not conversion candidates.
3. **Hardware decisions**: T2 decides SRAM size/mirroring (8K/4K/2K); T6a/T6b
   decide the external CHR window; the timing sweep ranks SMB3 and Captain
   Tsubasa II as scanline-offset fragile and many titles as CPU-skew fragile.
4. **One flash image**: `custom_rom/np_launch11.bin` (`21e137e7…`) is built
   and gated; it is not flashed because the chip is unsoldered.  Row D is now
   real Bomberman, the probe is at `$1A00`, and the `EXP ` CHR-RAM labels are
   in the menu.

## 6. Next process

1. Solder/flash `np_launch11.bin` and decode probe v2: T1, T3, T4, T5, then
   the T2 map pitch (`$18/$14/$12/$10`).
2. If T2 reports 2K/4K, run the board survey with `--sram=2k/4k`; Metroid and
   Maniac Mansion are the at-risk titles.
3. T6a/T6b decide the CHR-RAM window; if absent, stop shim work for the
   `EXP ` titles and report the conversion/removal decision.
4. Update the hw_contract checker's custom-blob offset to the np_launch11
   loader layout before the final pre-flash sign-off.

**No flash was made.**  `custom_rom/np_launch9.bin` remains the last
hardware-tested image; `custom_rom/np_launch11.bin` is the single candidate.
