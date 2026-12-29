# What the VT18 manual, NESdev/MAME and the flash datasheet say about the open shim issues (2026-12-17)

Scope: the issues still open after the `95197d62` hardware run: MMC1/VRC CHR-ROM titles failing, the eight CHR-RAM titles showing wrong tiles, upper RAM `$0800–$0FFF` unusable, and whether the flash chip plays any part. Sources: VT18 datasheet A9 (page text in `research/evidence/menus/campaign5/lane_4/pdf_text/`), NESdev wiki VT02+/VT03 pages, MAME VT09 SoC source (hbmame mirror), and the repo's page-cited extraction of the Spansion datasheet (`docs/cvt_memif_flash_model_2026-12-15.md`). I could not open the flash PDF itself with my tools, so the flash conclusions rest on that extraction.

Labels: **A9-PRINTED**, **EXTERNAL** (NESdev/MAME, written by other people, not verified on our board), **HW-OBSERVED**, **INFERENCE**.

## 1. Bottom line

1. **Flash datasheet: nothing that explains the failures.** It could only matter through `$410B.D3 FWEN` (A9 p.27): with FWEN=1 CPU writes to `$8000–$FFFF` reach the flash command register. Neither the stock nor any custom image sets FWEN. The symptoms are graphics-only while PRG code runs from the same chip, so a flash-side cause is very unlikely.
2. **The `$8000+` forwarding map is corroborated.** NESdev's "VT02+ MMC3 Compatibility Registers" gives the same map as cvt's `legacy_mapper_write`, including the `$4105` index coupling and "bit 5 not forwarded". The agent's highest-ranked "unmodelled path" (legacy decode of `$8000+` writes) is now the least likely culprit. No source explains the MMC1/VRC failures; the suspects are in our shim code and in things the forward path cannot express (section 3).
3. **CHR-RAM: no source documents a writable 8 KiB CHR window.** A9 gives 2 KiB of internal video RAM plus `$4105.D5 IVRCH`. `$2018` VRWB is described as the three EVA address bits for CPU video access, not as a write enable. cvt's "nonzero VRWB selects an 8 KiB writable CHR array" has no printed support, and T6a FAIL fits that.
4. **Upper RAM: external sources and the board disagree.** NESdev and MAME say VT09+ (and therefore VT18) have a separate 2 KiB at `$0800–$0FFF`. T1 FAIL and four all-Alien images say it is not usable here. Unreconciled; the plan (keep everything below `$0800`) does not change.
5. **A9 p.27 contradicts the board on `$6000–$7FFF`.** It says FWEN=0 means writes there do not strobe XRWB; T2 shows writes stick with FWEN=0. Hardware wins. Keep FWEN=0.

## 2. Per-issue table

| Issue | VT18 manual (A9) | NESdev / MAME | Verdict |
|---|---|---|---|
| `$8000+` writes forwarded as MMC3 writes | p.27: FWEN=0 is the "old program method"; map not printed. p.50 item 2: old compatible mode is the default | Map printed: `$8000`→`$4105` (not bit 5), `$8001` by index→`$2016/$2017/$2012–$2015/$4107/$4108`, `$A000`→`$4106` bit 0 only, `$A001` not forwarded, `$C000/$C001`→`$4101/$4102`, `$E000/$E001`→`$4103/$4104` | Matches cvt write for write. Not the cause |
| `$4105` index coupling | p.26: low bits "unused" | `$4105` low 3 bits are the MMC3 index; a direct `$4105` write changes which register the next `$8001` hits (documented glitch in EmuVT: Mighty Bomb Jack) | cvt models it (index = live `$4105 & 7`) |
| MMC1 one-screen mirroring | p.27: `$4106` D1 = One Page mode, D0 = page | `$A000` forwards bit 0 only | The shims' `mirror_tab` maps MMC1 modes 0/1 to `$A000` values 2/3, which arrive as D0 = 0/1, i.e. V/H layout, not one-screen. See 3a |
| CHR-RAM | p.2/p.4: 2 KiB video RAM. p.26: IVRCH makes it "vector and character RAM both". p.10/p.13 Table A5/p.51 item 13d: VRWB = EVA bits for CPU video access | "VT02 can use NTRAM as CHR-RAM"; nothing about 8 KiB; `$2018` bits 0–2 = EVA bits for `$2007` accesses when address extension is on | 8 KiB writable CHR is undocumented. See 4 |
| Upper RAM | p.2: 4K program RAM. p.7 draws only `$000–$7FF` as zero page/stack RAM. p.15 labels `$1000` "RAM ($1000-$2000 Mapping)" | VT09+: `$0800–$0FFF` is extra RAM (MAME VT09 SoC adds `map(0x0800,0x0fff).ram()`); VT01–VT32 mirror `$0000–$0FFF` at `$1000–$1FFF` | Board says no (HW-OBSERVED). See 5 |
| `$6000–$7FFF` RAM | p.4: `X67CSB` selects it. p.27: FWEN=0 means no XRWB on writes there. p.28: external SRAM unavailable with 16-bit flash | "Optional WRAM if present on cartridge" | T2: real 8 KiB with FWEN=0 (HW-OBSERVED), so p.27 does not apply as written |
| Flash | p.27 FWEN; p.28 `$410D` for x16 flash | n/a | Excluded as a cause (section 6) |

## 3. MMC1 / VRC CHR-ROM titles

What the board shows: PRG banking through the shims works (every shim title runs), CNROM works (Solar Wars), MMC1 CHR-ROM titles fail (Tetris, Dragon Warrior black; Chip 'n Dale 2 garbled), VRC2b garbled.

What I read: the CNROM shim and the MMC1 shims drive the VT18 registers the same way (`STA $8000` index, `STA $8001` value, from RAM code), and CNROM works. So the forward path itself is fine and the difference is in what MMC1/VRC ask of it. Candidates, ranked by how well they fit "PRG works, picture wrong or absent":

a. **One-screen mirroring cannot go through the forward path (INFERENCE).** MMC1 control bits 1:0 = 0/1 mean one-screen; `$4106` D1 (One Page mode, A9 p.27) is the VT18 way to get it, and the forwarded `$A000` carries D0 only. The `low_shims.py` MMC1 `setmir` (`STA $A000`) never sets D1, and the VRC blocks there (`vrc_update`, `p0*`, `p1*`) contain no `$4106` write at all (the older `mapper_shim.py` VRC `ma` stub wrote D0 only). Whether Contra's `$9000` mirroring writes are handled elsewhere (loader parameter or a patch) I did not check. A title that boots with a one-screen control value would show a wrong or blank picture. Check, no hardware: per shim title, the set of MMC1 control values written in the cvt traces.

b. **PRG modes 0–2 collapse (agent's list #3, still open).** The forward path gives MMC3 layout (last 16 KiB fixed). MMC1 mode 2 (first bank fixed, `$C000` switchable) cannot be expressed; the shim maps every mode to mode 3. A9 Table C1/p.15 allow PQ2EN=1 (`$4109` for `$C000`) but `$E000` stays fixed. Check: per title, the set of PRG-mode bits written.

c. **Unpatched `$8000–$FFFF` writes leak into other registers.** Forwarded `$8000` even sets COMR7/COMR6 from the written byte (an MMC1 reset write `$80` sets COMR7 = CHR halves swapped); `$C000/$E000` even/odd hit the scanline-timer registers `$4101–$4104` (odd `$E001`/`$FFFF` enables the timer IRQ). cvt models the same, so it shows only if the write happens in the cvt run. Check: from cvt's flash-space-write census (`record_flash_space_write`), list every `$8000+` write each shim title executes outside the shim's own helpers.

d. **Index coupling race (INFERENCE, lower).** The MMC1/VRC `ap` helper does `STA $8000` then `STA $8001`. An NMI between them whose handler calls the shim changes the index, so the `$8001` lands in the wrong register. `SEI` (which the UxROM shim uses) does not mask NMI. cvt's interrupt phase differs from the board's, so a bounded cvt run does not exclude it. Direct register writes (`$2012–$2017`, `$4107/$4108`, single stores) avoid it, and direct writes are evidenced: the loader and the stock both write these directly.

e. **Placement fragility** (already in addendum 3): shim bytes sit in "unused" low RAM found by bounded runs. It does not explain a black screen at boot but can bite later in play.

Nothing in the manual or NESdev says the forward path misbehaves for MMC1-style traffic, so none of a–d is more than a lead. They are cheap to test side by side in experiment rows (section 7).

## 4. CHR-RAM titles

- A9 p.2/p.4: 2 KiB internal video RAM (nametables). A9 p.26: IVRCH lets that same 2 KiB act as character RAM too. NESdev agrees ("VT02 can use NTRAM as CHR-RAM"). The eight CHR-RAM games (Castlevania etc.) need up to 8 KiB of tile RAM, and the 2 KiB is shared with the nametables.
- VRWB (`$2018` D2:D0): A9 p.13 Table A5, p.10 and p.51 item 13d list it as EVA12:10 for "CPU RW mode"/"Extension CPU accessed mode"; NESdev says the same. All three describe an address field, not a write enable. The repo's own docs label the writable-window reading `UNDETERMINED-BY-IMAGE`, and the stock never sets VRWB nonzero.
- Consequence for cvt: in its default mode cvt gives the eight CHR-RAM titles a writable 8 KiB array the board may not have. On the board the picture comes from the packed CHR snapshot in flash, which fits "some tiles right, rest wrong" (addendum 3 already notes this). cvt has the switch: `set_no_external_chr_ram` (G4). **Outcome (see the update at the end): with G4 on, cvt reproduces the board's black/wrong CHR-RAM pictures, so cvt is not blind to this class.**
- One undocumented but plausible route (INFERENCE): A9 p.4 says `X67CSB` also asserts for CPU `$8000–$FFFF` with OA24=1. If the `$6000–$7FFF` RAM sits behind `X67CSB`, a video bank with VA24=1 (`$4100` bit 3) might make pattern fetches read that RAM, filled by CPU stores. `$2007` writes cannot fill it (one-bus mode has no video write strobe to it), so the game's CHR upload loops would have to be patched to store into `$6000+`. Untested; worth exactly one experiment row.
- Practical reading: for these eight titles the best a flash can offer today is the CHR snapshot, correct only for the captured scene. Proper per-scene CHR-ROM conversion is reverse-engineering work per title and is out of the current aim.

## 5. Upper RAM `$0800–$0FFF`

- External: separate 2 KiB on VT09+ (NESdev; MAME VT09 adds `$0800–$0FFF` RAM). VT18 is described as a VT09 with ADC/LCD controller.
- A9: 4K total, but only `$000–$7FF` is drawn as zero page/stack RAM (p.7), and `$1000` is labelled "RAM ($1000-$2000 Mapping)" (p.15).
- Board: T1 FAIL (count-coded, FFT-decoded), T1b FAIL, four all-Alien images with state in upper RAM, fixed by moving everything below `$0800`.
- Open possibilities (all INFERENCE): this board or mask behaves like VT03 (mirror), or the second 2 KiB is somewhere else (for example `$1000–$17FF`), or it needs an enable we have not found. None of the sources names an enable register.
- Cost/benefit: it does not block working games. If you want it settled, one probe row can write/readback `$0800`, `$0FFF`, `$1000`, `$17FF`, `$1800`, `$1FFF` against `$0000–$07FF` and report independence per address (count-coded beeps). Only useful if you want bigger RAM shims.

## 6. Flash datasheet

- Read mode needs no command; invalid command sequences only matter if a CPU write reaches the command register, which needs FWEN=1 (A9 p.27, repo flash-model doc).
- Stock writes `$410B` only as `$01–$05,$80`; custom images use `$80|PS`. FWEN is never set.
- Timing: access 100 ns against a 200–555 ns CPU cycle and ~186 ns PPU dot; the repo's check found 0 timing-risk events on the stock.
- The stock reads the same chip for PRG and video and works, so a read-path fault would hit the stock too.
- Verdict: no lead. Do not set FWEN=1 anywhere (it disables the legacy forward path and sends game `$8000+` writes to the flash).

## 7. What this changes in the final-image plan

1. **CHR-RAM rows:** do not use a VRWB "writable window" variant. Regular row = packed snapshot (tier T3, expect wrong tiles after scene changes). One experiment row for SRAM-as-video; none for VRWB.
2. **MMC1/VRC experiment rows:** one alternate with direct register writes (no `$8000/$8001` aperture) and `$4106` written directly with D1 for MMC1 modes 0/1; a second with the shim in ext SRAM. Run the static checks 3a–3c before building them.
3. **cvt:** run the eight CHR-RAM titles with G4 on and compare with the board's symptom. If it matches, cvt becomes useful for judging CHR-RAM changes.
4. **Optional probe row:** upper-RAM independence sweep (section 5).
5. **Expectation:** about 15 no-shim titles plus Solar Wars are the safe set; MMC1/VRC are uncertain; CHR-RAM titles are probably partial.

## Update 2026-12-17 afternoon: what commit d112e725 found

The agent ran the static checks (Step A2) and G4 and committed `np_final.bin` (`74a2dc3f…`).

- **3a confirmed for Tetris:** it writes MMC1 control `$10`, which is PRG mode 0 with one-screen lower mirroring. The old shim could not express that; the new one writes `$4106` with D1 set (A9 p.27 only; no stock title does this, so it is T2).
- **3c confirmed:** four shim titles execute unpatched `$8000+` writes: Bionic and Chip 'n Dale 2 (`INC $FFE1` at reset), Chessmaster (`INC $9FFF/$BFFF/$DFFF/$FFFF`), and Dragon Warrior (`INC $FFDF` about once per frame, 1021 hits in 1200 frames). Odd-address hits forward to `$4104` (timer IRQ enable). Dragon Warrior is the best new candidate for its black screen on the board. All are NOPed in `np_final`.
- **G4 reproduces the board for CHR-RAM:** Battle Chess and Indiana Jones go black/one-colour (the board showed black for at least one of them), the others lose colours. cvt's default writable-CHR array was hiding this. Regular CHR-RAM rows are now packed flash snapshots (T3).
- **Still open:** the MMC1/VRC rows change several things at once (ext-SRAM placement, direct stores, one-page mirroring, leak NOPs, real REG1/REG2 mapping), so two experiment rows cannot say which change mattered if both fail.

## Sources

- VT18 datasheet A9 pages 2, 4, 8, 10, 11–13, 15, 26–28, 49–51 (repo text extraction).
- [VT02+ MMC3 Compatibility Registers](https://nesdev.org/wiki/VT02+_MMC3_Compatibility_Registers), [VT02+ Registers](https://nesdev.org/wiki/VT02+_Registers), [VT02+ Video Modes](https://nesdev.org/wiki/VT02+_Video_Modes), [VT02+ PRG-ROM Bankswitching](https://nesdev.org/wiki/VT02+_PRG-ROM_Bankswitching), [VT02+ CHR-ROM Bankswitching](https://nesdev.org/wiki/VT02+_CHR-ROM_Bankswitching), [VT03](https://nesdev.org/wiki/VT03), [VTxx](https://nesdev-wiki.nes.science/wikipages/VTxx.xhtml), [NES 2.0 Mapper 256](https://nesdev.org/wiki/NES_2.0_Mapper_256).
- [MAME VT09 SoC source (hbmame mirror)](https://git.redump.net/hbmame/plain/src/mame/machine/nes_vt09_soc.cpp).
- Repo: `cvt/src/machine_bus.cpp` (`legacy_mapper_write`), `tools/custom_nes/low_shims.py`, `tools/custom_nes/mapper_shim.py`, `docs/cvt_memif_chr_ram_audit_2026-12-16.md`, `docs/cvt_memif_flash_model_2026-12-15.md`, `docs/cvt_memif_low_ram_layout_2026-12-16.md`, `research/evidence/frozen_model/CHR_RAM_VRWB.md`.
