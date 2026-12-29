# Shim blockers: follow-up instructions (2026-12-12 evening)

Inputs read: docs/shim_repair_findings_2026-12-12.md, tools/custom_nes/{probe_gen.py,loader_v2.py,mapper_shim.py},
research/evidence/frozen_model/CHR_RAM_VRWB.md, cvt/src/machine_bus.cpp (legacy_mapper_write, ppu_vram_*).

## Why the two blockers are the wrong problem

1. G2 (`$0800-$0FFF` mirrors `$0000-$07FF`) is contradicted by hardware. probe_gen.py t1() stores $5A at
   $0000, $A5 at $0800, $3C at $0FFF and then requires $0000 to still read $5A. A 2 KiB mirror makes that
   fail. Silicon gave the loud (pass) beep. A9 p.4 lists 4 KiB program RAM, and the stock image itself writes
   $0800-$08FF. So the shim RAM window is real RAM and "move the shims into ROM" has no evidence behind it.
2. G2 and G3 both "reproduce the matrix exactly" only because the matrix is coarse: any gate that breaks the
   shims fails all 7 titles. A gate that reproduces a coarse matrix is not evidence for its mechanism.
3. Confound: 5 of the 7 failing titles are CHR-RAM games (Castlevania 3, Bionic 4, Mega Man 17, Metroid 20,
   Battle Chess 30; CHR_RAM_VRWB.md lists ten). cvt gives them a writable 8 KiB CHR window whenever
   $2018.D2:D0 != 0. CHR_RAM_VRWB.md labels the board strap that would back it UNDETERMINED-BY-IMAGE, and the
   stock image never sets VRWB != 0. A9 gives only 2 KiB of internal video RAM. No CHR-RAM title is in the
   working set, and all six working titles use CHR ROM. Only Contra GS and Solar Wars are CHR-ROM titles that
   use shims, so they are the clean tests of the shim path.

## Tasks, in order

### 1. Relabel and add the gate that separates the two classes (zero flash)
- Mark G2 REFUTED-BY-HW (T1) and G3 UNDETERMINED in docs/shim_repair_findings_2026-12-12.md.
- Add G4 `--no-external-chr-ram`: with VRWB != 0 and Type 1 addressing, `$2007` writes are dropped and pattern
  fetches return the flash/open-bus value (no writable window). IVRCH 2 KiB model unchanged.
- Run np_launch9. Predict: G4 fails exactly the CHR-RAM titles and passes all CHR-ROM titles. Compare symptoms
  to the matrix (Castlevania garbled and boots; the rest black). Report which of the 7 failures G4 explains.
  The residual (Contra GS, Solar Wars, and anything G4 does not reproduce) is the real shim work.

### 2. Shim bugs visible in the source (fix regardless; prove with `--ram-init=random`)
- State init: loader_v2.py initialises only $0F00-$0F06 (REG0=$0C). `$0800-$0FFF` is not cleared, so it is
  random on silicon and zero in cvt. VRC shadows $0F30/$0F31/$0F32 (initial_state() sets $0F31=1), the VRC
  nibble arrays $0F40-$0F57 and the MMC2 state are never initialised by the loader. Make initial_state() the
  single source and have the loader apply it per title, then show cvt passes under --ram-init=random|ff|aa.
- Flags: every shim ends `PLP; PLA`, which leaves N/Z from A instead of the caller's flags. Use
  `PHP; PHA ... PLA; PLP`.
- MMC1 apply_prg decodes control bits 3:2 wrongly (only mode 3 is right).
- Copy only the title's own shim (done in np9; keep it).

### 3. Blocker 1 (aperture shim) is not a D6/D7 problem
- The launch sequence writes `$4105 = $03FD`, which is $20 for chr_ram titles and $00 otherwise. D6/D7 are
  already 0. `LDA #6; STA $8000` therefore changes nothing in D7:D6, and legacy_mapper_write already keeps D5.
  Do NOT change legacy_mapper_write forwarding.
- Robust rule: bake K = the title's launch `$4105` value into BOTH select bytes (`LDA #(6|K)`, `LDA #(7|K)`).
  This is safe whether silicon keeps D5 or takes it from the write.
- UxROM aperture shim (about 33 B):
  ```
  shim2: PHP / SEI / PHA / ASL A / AND #$3F / PHA
         LDA #(6|K) / STA $8000 / PLA / STA $8001
         CLC / ADC #1 / PHA / LDA #(7|K) / STA $8000 / PLA / STA $8001
         PLA / PLP / RTS
  ```
- Find the real reason it black-screens in cvt: run `--reglog` for the direct-write and aperture variants on
  Mega Man, diff at the first divergence, and name the register and the cvt consumer. Report it.

### 4. Blocker 2 (space) goes away
- Do not relocate shims to ROM. Metroid and Solar Wars have 0 free bytes in the last bank, so RAM is the only
  home for them anyway, and T1 says that RAM is real.
- If a ROM-resident shim is ever required, specialise it per title from the observed (register, value) set in
  a cvt run: CHR-RAM titles need no CHR-register code at all, Metroid needs about the $E000 PRG register plus
  mirroring, CNROM is 48 B.

### 5. One flash image whose rows separate the causes
- Probe v2 (internal RAM only, distinct PITCH for pass and fail, one pitch per test, results always in the same order):
  - T1 as is. T2 split into $6000, $7000, $7FFF.
  - T6a external CHR-RAM: set `$2018 = (sub<<4)|1`, `$2010=0`, write $A5/$5A through `$2006/$2007` at
    $0000/$1000/$1FFF, read back. T6b the same with IVRCH ($4105.D5). This answers the CHR-RAM question.
  - TW1 runtime direct `$4107` write with FWEN=0, TW2 runtime aperture write, TW3 direct write with FWEN=1; each
    followed by a read of a per-page marker through `$8000`.
  - TS shim self-test: copy the real UxROM and CNROM shims to their RAM addresses, JSR them with known inputs,
    read the markers, one pitch per family.
- Shim rows: Contra GS and Solar Wars each as (a) current shim with the state-init fix, (b) CNROM null-shim
  control (shim body is just RTS) to separate "shim body" from "call path".
- Keep Alien 3, Batman, SMB3, Bomberman and Mario 1 as regression rows. Fix row D (real Bomberman bytes).
- If T6a/T6b fail on silicon, the ten CHR-RAM titles need CHR-ROM conversion or removal; no shim work can
  fix them. Report that decision to the user instead of building more shim variants.

### 6. Report
Per row: expected outcome under each hypothesis (CHR-RAM absent, shim body, state init, runtime direct writes).
Update research/evidence/hw_observations.json. Keep the audio patch out. Default cvt behaviour unchanged.
