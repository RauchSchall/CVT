> **CORRECTION 2026-12-19 — read `docs/HARDWARE_FACTS.md` first.** There is **no external SRAM** on this board. The VT18 has only a 4 KiB on-chip program RAM and a 2 KiB on-chip video RAM; `$6000–$7FFF` is the `X67CSB` external-SRAM area and is **unavailable in 16-bit flash mode** (A9 p.28). Everything below that treats `$6000–$7FFF` as 8 KiB writable RAM (§2 "Ext SRAM … real 8 KiB RAM", §2b "T2 shows they store", §3.2 "ext SRAM as RAM/execution", §4.B shim-in-ext-SRAM, §4.C "SRAM-as-video") is **WRONG/RETRACTED**. CHR-RAM titles cannot be fixed on this board (no writable pattern memory); there is no SRAM-as-video path.
# Build the ROM that plays the games — agent prompt (2026-12-17)

This supersedes the research direction of the cvt memory-interface prompts and addenda 1–4. Do not extend the model, write new hypothesis matrices, or open new reverse-engineering threads unless a step below needs one. cvt stays as a gate. **The deliverable is a flashable image in which the user's games run, plus a one-page test sheet.**

## 1. Goal and budget

- The user's 29 library titles, the custom boot art and the custom menu, on the VT18 board, in as few flashes as possible. Flashing means desoldering the chip, so the target is **one flash that works, two at most**.
- If a flawless image is not achievable in one go, flash 1 = best shot at every title **plus experiment rows at the very end of the menu** (behind the regular games). The user tries the rows and reports which ones work. Flash 2 promotes the winners and removes the experiments (or keeps a few diagnostics at the end if they cost nothing).
- Say up front, per title, how likely it is to work and why. Never describe an image as "just works" unless every regular row is on a mechanism with hardware evidence.

## 2. What the board has already shown (HW-OBSERVED unless marked)

Source: `research/evidence/hw_observations.json` and the 2026-12-16 results docs; verify there.

- Boot art, menu and the launch path work when everything the loader keeps (slot at `$03FE`, parameters at `$03F0–$03FF`, launch blob at `$0300`, dispatch vector `$03EA/$03EB`, page 3 preserved) is **below `$0800`**. Putting any of it in `$0800–$0FFF` gave all-Alien on four images; RAM above `$07FF` is unusable on this board (INFERENCE for the mechanism, not needed).
- Working: Alien 3, Batman, Bomberman (all variants), Super Mario 1, Super Mario 3, Solar Wars (CNROM shim at `$00B0–$0100` with a patched clear stub). Ext SRAM `$6000–$7FFF` is real 8 KiB RAM (probe T2 class 4); code ran from `$6100` in np9.
- Not working on the board: MMC1 titles (Tetris, Dragon Warrior black; Chip 'n Dale 2 garbled), Contra GS (VRC2b, garbled), and the eight CHR-RAM titles (Castlevania, Mega Man, Metal Gear, Indiana Jones, Battle Chess, Bionic Commando, Metroid, Maniac Mansion) show wrong tiles. cvt passes all of them, so cvt is blind to the cause. Probe results: T3, T4 PASS (flash read and bank formulas fine); T5 uninformative; T6a/T6b FAIL but their expectations come from an unvalidated model.
- Of the 29 library titles, about 15 need no shim (6 seen working) and 14 need one (1 seen working).

## 2b. What the VT18 manual and NESdev add (research of 2026-12-17; evidence in `claude/vt18_manual_nesdev_findings_2026-12-17.md`)

- The flash datasheet gives no lead. Never set `$410B.D3` FWEN=1: it disables the legacy `$8000+` forward path and sends game writes to the flash command register.
- NESdev's "VT02+ MMC3 Compatibility Registers" prints the same `$8000+` forward map as cvt's `legacy_mapper_write`. Treat the forward path as correct; do not spend time re-deriving it.
- Forward path limits that shims must respect: `$A000` forwards bit 0 only (no one-screen mirroring; that needs a direct `$4106` write with D1 = One Page mode, A9 p.27); `$8000` even forwards D7/D6 into COMR7/COMR6; `$C000/$E000` even/odd hit the timer registers `$4101–$4104`; `$4105` low 3 bits are the live MMC3 index, so `$8000` then `$8001` is not atomic against an NMI whose handler also calls a shim (SEI does not mask NMI). Direct single-store writes to `$2012–$2017` and `$4107/$4108` avoid that and are evidenced (loader and stock do it).
- CHR-RAM: no source documents a writable 8 KiB CHR window. A9 has 2 KiB internal video RAM plus `$4105.D5` IVRCH; `$2018` VRWB is the three EVA address bits for CPU video access (A9 p.10, p.13 Table A5, p.51 item 13d; NESdev VT02+ Video Modes), not a write enable. cvt's nonzero-VRWB "8 KiB writable array" has no printed support and T6a FAIL fits that.
- Upper RAM: NESdev/MAME say VT09+ has a separate 2 KiB at `$0800–$0FFF`; the board does not behave that way (T1 FAIL, four all-Alien images). Unreconciled; rule 3 stands.
- A9 p.27 says FWEN=0 means writes to `$6000–$7FFF` do not strobe XRWB; T2 shows they store. Hardware wins; FWEN stays 0.

## 3. Hard rules

1. **The proven path stays byte-identical.** The loader's functional core (slot save to `$03FE`, the clears with page 3 preserved, template copy, dispatch), the per-game routines of the six working titles, and the menu code must be byte-identical to the image flashed as `95197d62`, except for list/record data. Diagnostic tone blocks (B1–B4, stage beacons) must not play on library rows: use the existing `beacon_slots` gate so they run only on experiment slots. Deliver a byte-level diff report against `95197d62` and justify every difference.
2. **Nothing in a regular row may depend on a mechanism without hardware evidence if an evidenced alternative exists.** Evidenced mechanisms: the no-shim path (native legacy mapper writes), low-RAM shims below `$0800`, ext SRAM `$6000–$7FFF` as RAM and as an execution area (np9 probe), direct writes to `$4100–$410B` as made by the stock and by the working launch blob.
3. Nothing above `$07FF` in RAM, on any row, including experiments (except where an experiment row exists to test exactly that).
4. Each row gets an evidence tier in the release JSON: **T0** seen working on the board in an image with these bytes for this row; **T1** same mechanism as T0, different title; **T2** unproven mechanism; **T3** depends on unvalidated hardware behaviour (CHR-RAM).
5. Gates: stock 240/240 and digest unchanged; the whole preflash gate under `full4k` and `mirror2k`; launch identity and slot-alias gates. Passing them is necessary and was shown insufficient (they passed every failing image), so they never upgrade a tier.

## 4. Work, in this order

### Step A — recipe book from the stock (no hardware, no new model)

The stock 240-in-1 contains NES titles that originally used MMC1, UxROM, CNROM and CHR-RAM boards and runs them on this chip. That is the only hardware-proven recipe for these classes. For every stock title whose original mapper is MMC1, UxROM, CNROM, VRC-like or CHR-RAM (use the catalog / launch maps / feature files already in the repo):
- how its bank switching is done (patched write sites, register sequence, which `$4100–$410B`, `$2012–$2018`, `$201A` values, whether code runs from RAM),
- how its CHR is provided (CHR-ROM conversion, bank registers; the stock never sets `$2018` VRWB or `$4105.D5`, so list how CHR-RAM games, if any, are handled),
- which of those patterns the custom shims already match and where they differ.
Write one page (`docs/np_final_recipes_2026-12-17.md`) with the recipe per class and cite the stock title and address. Where a custom shim does something the stock never does (for example the single-write collapse of the MMC1 serial protocol, burst writes of `$2012–$2017`), flag it. Prefer redesigning the shim to the stock's pattern over keeping a pattern with no evidence.

### Step A2 — static checks on the shim titles (no hardware, before building rows)

For each of the 14 shim titles, from the existing cvt traces and the flash-space-write census:
1. The set of MMC1 control values written (mirroring bits 1:0 = 0/1 are one-screen; PRG-mode bits 3:2 = 0/1/2 are modes the shim collapses to mode 3). Check Contra's `$9000` mirroring path, since the VRC blocks in `low_shims.py` contain no `$4106` write.
2. Every `$8000–$FFFF` write the title executes outside the shim's own helpers (these leak into `$4101–$4106`).
3. Run the eight CHR-RAM titles with `set_no_external_chr_ram` (G4) on and report whether the result matches the board's "some tiles right, rest wrong" symptom.
Report the findings in the recipe page; any hit becomes a fix in the regular row or an alternate in an experiment row.

### Step B — best shot for every regular row

Order the rows as the user's library is ordered today. For each title:
- no-shim (T0/T1): keep exactly as built.
- shim titles: implement the best-supported fix from Step A. Candidate strategies, to be chosen by evidence per class (do not pick by cvt result alone):
  1. shim code and state in a per-title free region of ext SRAM `$6000–$7FFF` (needs the title's own use of that area checked; several MMC1 titles use PRG-RAM);
  2. shim code in flash (a fixed-bank free run), state in ext SRAM, so no RAM code at all (as already done for Chip 'n Dale 2);
  3. translating the game's mapper writes into the **native legacy path** that the working MMC3 titles use, if the mapper's feature set can be expressed that way;
  4. patching the game's bank-switch sites to write the VT18 registers directly in the same pattern as a stock title of that class (Step A).
- CHR-RAM titles: do not rely on a `$2018` VRWB "writable window" (section 2b). Regular row = the packed CHR snapshot in the title's flash video window, with the bank mapping audited against A9 p.10/p.13 and the Battle Chess template/video overlap fixed; tier T3, expect wrong tiles after scene changes. If Step A finds a stock-proven way to provide CHR for a CHR-RAM game, use it instead.
- Anything that cannot be given a plausible fix stays in the menu as a regular row only if it costs nothing; otherwise move it behind the working games and mark it `?` in the title.

### Step C — experiment rows at the end of the menu

Reuse the six launch-path diagnostic slots (Bomberman A/B/C/F/G, Fairy's Treasure E): the launch path is proven, so they are free. Keep P1 and P2 only if they still add information (P2 per-mapper shim self-tests are the most useful). Total rows must stay within the existing 37-slot tables (`$F200` K table, `$F250` mask table); do not move tables.
- Use the rows to test **alternative implementations of the same failing class on one representative title**, side by side, so one flash separates them. Suggested allocation (adjust after Step A):
  - MMC1 CHR-ROM on Tetris: current shim as regular row; alternate 1 = direct register writes (no `$8000/$8001` aperture) plus a direct `$4106` write with D1 for MMC1 one-screen modes; alternate 2 = the shim in ext SRAM.
  - CHR-RAM on Castlevania: the snapshot row above as the baseline, plus one SRAM-as-video row (CPU-filled `$6000–$7FFF` RAM read as video through a VA24=1 bank, `$4100` bit 3; the game's CHR upload loops patched to store into it; A9 p.4 `X67CSB` note; INFERENCE). No VRWB-window row.
  - Optional probe row: upper-RAM independence sweep at `$0800`, `$0FFF`, `$1000`, `$17FF`, `$1800`, `$1FFF`, count-coded beeps, only if the slot is free.
  - VRC2b (Contra GS): one alternate.
  - A copy of Solar Wars on the new placement next to the proven one (labelled), only if the new placement is being used elsewhere.
- Name rows `EXP <CLASS> <VARIANT> <TITLE>` so the user can follow the sheet. Beacons and tone counts only on these rows.
- Every experiment row must be safe: a crash must return to the menu on reset and must not touch anything the regular rows rely on.

### Step D — deliverables

1. `custom_rom/np_final.bin` (diagnostic-tone-free on library rows) and its release JSON: per row, tier, mechanism, what is unobserved.
2. `docs/np_final_test_sheet.md`: one table, in menu order, for the user to fill in while testing: row, what a pass looks like, what to note if it fails (black / garbled tiles / no sound / returns to menu / hangs). Experiment rows say which regular row each one is an alternative to. Keep the whole sheet to one page.
3. Byte-diff report against `95197d62` (rule 1), the Step A recipe page, and gate results under both RAM models.
4. A short "if flash 1 shows X, flash 2 does Y" table covering each class (no-shim, MMC1, UxROM, CNROM, VRC, CHR-RAM).

## 5. Reporting

Final message: which titles are T0/T1/T2/T3 and your honest estimate of how many of the 29 will work after flash 1; the experiment rows and what each decides; everything you changed on the proven path. No new research docs beyond the recipe page and the test sheet.
