# np_launch3: black screen on game selection, compared with the stock launch chain (2026-12-10)

Static read of the build tooling on `main` (HEAD `403c2d53`) plus the stock-launch research files. The flash images are binary and cvt was not run, so nothing here is measured. Labels: FACT (read in source), INFERENCE, HYPOTHESIS.

## What np_launch3 is (FACT)
- `np_launch3.bin` = `np_launch2.bin` + two palette bytes (`boot_press_start.py` asserts only `PAL_LOW/PAL_HIGH` change, both in group B). Its launch code is np_launch2's.
- `np_launch2.bin` = `hack_full_noplayer.bin` with the 149-byte launch blob at `0xE7E0D6` rewritten (`patch_launch.py`): `$410B.D7` set, `$411E=0` added, the `$4030/$4010/$4012/$4013` clears dropped.
- `hack_full_noplayer.bin` = `hack.bin` minus group A (audio), group G (blink) and the bulk `0xAA` erase outside written ranges (`build_noplayer.py`).
- `np_launch4.bin` (commit `403c2d53`, 2026-12-10 19:57) = np3 with `JMP ($03F8)` replaced by `JMP ($FFFC)`. No hardware result known.

## What the hardware result already says
- Title screen and menu run on silicon. So the boot art (B), the menu tables (D) and the noplayer base are fine, and the earlier dead boot came from group A (audio patch) and/or the bulk erase.
- "Black and silent after selection" does not discriminate. The stock menu already zeroes `$4015` at `$D213/$E828`, and the blob writes `$2001=0`.

## Stock launch chain (proven on silicon) vs custom chain
Stock (`transform_stub_decode.txt`, `worker7.md`): menu reader `$E7B9/$E86F` copies the 12-byte descriptor to `$0200-$0207`; `$E920` copies the stub `$E9A4-$EA93` to RAM `$0208`; the stub runs from RAM and writes, in order, `$410B` (plain ps), `$4107-$410A` (four consecutive absolute pages), `$4100` (`V & $77`), **`$4139` (`((V&$80)>>4)|1`), `$413F` (`$1F`)**, `$2018`, `$201A`, clears `$0300-$03FF`, `$411C=5`, then plain `JMP ($FFFC)` straight into the game's own reset code. The stock game image then runs its own preamble (entry prologues such as `a9 c5 8d 1c 41` or `78 d8 a0 00 8c 00 20`).

Custom (`final_build.patch_menu`, `loader_v2.py`, `patch_launch.py`): the same RAM stub position, but the stub writes only `$4100=$77`, `$4107-$410B=0`, `$411C=5`, then `JMP ($FFFC)`. That reaches a loader page at `0xE7E000` (PRG block 7). The loader clears RAM `$0000-$02FF` and `$0400-$07FF`, copies the 149-byte blob to `$0300` and the mapper shims to `$0A20-$0F9F`, and jumps to a per-title routine that fills `$03F0-$03F9` and jumps to the blob. The blob programs `$4108/$4107/$4109/$4105/$4106/$410B/$410A/$2010/$2012-$2018/$201A/$4015/$4017/$411C/$411E/$4101-$4104`, blanks the PPU, writes `$4100` last, and jumps to the game through the cached vector (`$03F8`).

## Differences, ranked (HYPOTHESIS unless stated)
1. **`$4139` and `$413F` are never written by the custom launch.** FACT: the stock stub writes both on every launch, and the stock reset code near `$FC88-$FC92` also writes `$413F` and does a read-modify-write on `$4139` (plain-decode listing in `a9_c_reset_disasm.txt`, needs a swap45 decode). FACT: cvt does not model them (`machine_bus_test.cpp`: the write goes to the open-bus latch), so a cvt gate cannot see the omission. FACT: the np_launch2 "stock plate match" decoded only `0x07FC0B-0x07FC3E`, so these writes were never in scope. Their meaning is not in the A9 text I could find. UNKNOWN whether the menu has already set them before launch.
2. **The stock game's own preamble is absent for custom NES titles.** Stock games re-program the mapper and chip state in their first instructions; custom titles jump straight into raw NES code, so the blob's final register state is the only setup, and its NES-specific parts (`$4105`, `$4106`, `$2010-$2018`, `$4101-$4104`, legacy-aperture assumptions, RAM mapper shims) have never run on silicon.
3. **Two extra hops never run on silicon:** the loader page at block 7 (`$4100=$77` plus zero banks making `0xE7E000` the fixed `$E000` page, per cvt's A9 Table B formula) and execution of the RAM blob. Equivalent to the stock mechanism under the A9 model; unproven on silicon.
4. **Bank programming style differs.** Stock writes absolute pages into `$4107-$410A`; the blob writes relative pages plus `$4109=$3E` and `$410A=group`. Equal under cvt's formula (`page = ($410A & pq_mask) | (reg & tpa_mask)`); stock never exercises the mismatch at launch. Low probability.
5. **`$4100` is written immediately before the jump.** Stock has several hundred cycles between the last bank write and the first fetch from the new mapping. Low probability.
6. **np_launch4 (`JMP ($FFFC)`) tests only the vector read.** Not recommended as a standalone flash.
- Checked and not suspect: 4 KiB CPU RAM is A9-documented (p.15), so the shims above `$0800` are legal; NMI cannot hit during the chain if the menu disables it, as in stock.

## Plan: one flash that decides between them
The menu works on silicon, so the next image can list several rows that launch the same title through different mechanisms and the user tries each row.
- Row A: np3 launch (the failing baseline).
- Row B: np3 + the stock `$4139/$413F` writes in the stub/blob.
- Row C: the blob reduced to the stock stub's register set only (banks, `$4100`, `$4139`, `$413F`, `$2018/$201A`, `$411C=5`) + `JMP ($FFFC)`.
- Row D: a stock title launched through the custom loader and blob with the stock register values (control). If D runs, the loader hop and blob execution are fine and the fault is NES-title-specific; if D fails, the hop itself is the problem.

## Update 2026-12-11: the user has only tried Alien 3 on np_launch3
- FACT (`custom_rom/work/catalog.json`, `custom_rom/artifacts/.../alien_3__europe/NOTES.md`): Alien 3 is mapper 4 (MMC3), 128 KiB PRG + 128 KiB CHR, loader slot 0. cvt notes say it needs the `$4101` scanline counter and the MMC3 CHR windows (`$2012-$2017`). That is the most demanding launch configuration in the image.
- FACT (`final_build.py` comment): a descriptor id that does not resolve falls back to loader slot 0, which is ALIEN 3. So "every row looks like Alien 3" is a possible symptom of a wrong id read, not only of a bad hand-off.
- FACT (`catalog.json`, read through id 2 only): Bomberman = mapper 0, 16 KiB PRG + 8 KiB CHR (NROM-128). Excitebike, Lode Runner and Super Mario Bros 1 are probably NROM too; not verified.
- So one failing title does not show that the hand-off is broken. It may be MMC3-specific.

### Zero-flash test on the chip as it is now
Launch Bomberman, Excitebike, Lode Runner and Super Mario Bros 1 from the menu. Report per title: boots / black + silent / garbled / frozen with sound.
- Any NROM title shows a picture (even garbled): the hand-off works. The fault is MMC3-specific (bank plate, `$4106`, CHR windows `$2012-$2017`, `$4101` timer). np3 is already a usable image for the titles that boot. Next flash = np3 + the MMC3 fix only. No variant machinery.
- Every title black + silent: the hand-off or loader hop is at fault. Build the single-flash image with runtime-selectable launch variants (below).

### Single-flash release candidate (all-black branch)
- Base = np_launch3 unchanged except the launch: boot art, menu, all 31 titles, no audio patch, no change to the erase policy.
- The launch variant is chosen at game-select time: none held = B (np3 + stock `$4139/$413F` writes), hold a chosen button = C (stock-minimal register set + `JMP ($FFFC)`), hold another = A (np3 as is). Pad read must be minimal and cvt-tested with button injection. If the agent judges the pad read too risky, fall back to one extra TEST page with Bomberman and Alien 3 in variants A-C.
- The audio patch and the PCM player stay out until a launch works on silicon. They are a separate flash.

## Agent prompt (diagnostic image, rows A-D)
Written 2026-12-10. Use it for the all-black branch only, after the zero-flash test.

```
Goal: find why np_launch3.bin boots to the title screen and menu on the real VT18 but black-screens (silent) on game selection, while QSS_RetroGamer_stock_rom.bin launches its games on the same hardware. The original ROM is the only oracle. cvt cannot see unmodelled registers, so gates that pass in cvt prove nothing about them. The user flashes rarely; deliver zero-flash analysis plus one multi-row diagnostic image.

Step 1 - stock hand-off register log. In cvt on QSS_RetroGamer_stock_rom.bin, launch 6 stock titles of different PS/block (include ps 0, 2, 3 and one in block 7). From the moment the menu enters the RAM stub at $0208 until each title's first NMI, log every write to $2000-$201F and $4000-$41FF (address, value, PC) plus the final bank-register state. Include writes the stock title performs in its own preamble. Produce the union and the per-title differences.

Step 2 - same log for np_launch3 launching 3 custom titles. Diff against Step 1. List every register the stock hand-off writes that the custom hand-off never writes (expect $4139, $413F; check the stock reset code at $FC00-$FCFF with tools/dis6502.py using the swap45 decode, and replicate its writes, not just $FC0B-$FC3E), and every register the custom hand-off writes that stock never does.

Step 3 - decode in full (swap45-aware) the stock reset/preamble code at $FC00-$FCFF of image 0 and of three stock game images, and state what $4139 and $413F values each leaves behind.

Step 4 - build tools/custom_nes/build_launch_diag.py producing custom_rom/np_launch_diag.bin from np_launch3.bin, changing only group D/F ranges, with one GAME SELECT row per variant of the same title: A = np3 launch; B = A + stock $4139/$413F writes; C = blob cut to the stock stub's register set + JMP ($FFFC); D = a stock title (e.g. Fairy's Treasure, ID 29, descriptor $06C386, image 2) launched through the custom loader and blob with the stock register values and the stock vector read. Row titles must say which variant they are. The stock title's PRG/CHR must be byte-identical to the original. Keep the loader page within its budget.

Step 5 - gates and report. In cvt each row must launch its title and reach gameplay (frame-identical to np3 for rows A-C). Print SHA-256 and a manifest of changed ranges versus np_launch3.bin. Report per step with evidence labels (IMAGE-PROVEN / A9-PRINTED / INFERENCE / UNDETERMINED), and for each row what alive/dead on hardware would mean. Do not change cvt behaviour and do not touch np_launch4.bin.
```
