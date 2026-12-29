# Why every custom game black-screens after np_launch3..np_launch6: stock-ROM and datasheet research (2026-12-11)

Question (user, 12:00): np3 and np6 both fail (Alien 3 and Bomberman: black, silent, reset returns to the menu). np8 (Bomberman relocated to block 0) is built, not flashed. Research the stock ROM: what can still be the cause for ALL custom games? If it is the use of several blocks, propose how to implement the fix.

Labels: FACT = read in source/evidence this session. A9-PRINTED = datasheet text. INFERENCE / HYPOTHESIS as marked. Static reading only: I could not run cvt or open the flash images. A planned parallel sweep of all 59 datasheet pages by sub-agents hit a usage limit and did not run; I read pages 4, 15, 16, 32, 33 and `docs/FROZEN_MODEL.md` myself.

## Result in one paragraph
No cause is proven. Cross-block use is stock-normal and is the least likely cause. What np3 to np6 changed (hand-off registers, `$4139/$413F`, vector read, page-3 clear and dwell) is now excluded as a sufficient fix. The only code every custom title runs that none of those iterations touched is the block-7 loader plus the blob's NES-specific register writes. Those have never run on silicon in any working form, and they rely on three things the stock image never exercises (below). The next flash should be one image that tests those at once and shows the failing stage by sound.

## What the evidence already excludes
- **MMC3-specific faults.** Bomberman is NROM-128 (`catalog.json`: mapper 0, 16 KiB PRG, 8 KiB CHR) and fails identically to Alien 3 (mapper 4). FACT (user result, np6).
- **Missing `$4139/$413F`, wrong vector read, missing page-3 clear/dwell.** np6 has all of them (`stock_handoff_contract.json`, hw_observations np6 row) and is still black. FACT.
- **Multi-block use as such.** The stock launch sets program and video blocks the same way for stock titles: descriptors in `launch_map_240.json` show `$4100=$42` (program block 4, video block 2), vector pages `$8FFFFC` and `$97FFFC` (block 4). The A9 map (p.15/p.16) lets `$4100` D7:D4 pick the 2 MiB program block and D3:D0 the video block; blocks 4-7 sit behind a second flash chip select (p.4 `XFCS1B`, OA23=1). The stock image proves block 4 reads; I did not verify that stock titles launch from blocks 6 or 7 (UNKNOWN, step Z1 below).
- **`$411C` hand-off bits.** p.32: D1 PCMBEN also switches where the `$8000-$BFFF` high bank comes from (p.15: `$4110/$4111` when D1=1). Both stock and custom end the hand-off with `$411C=$05` (D1=0), so no difference. D0 IRQVS (vectors from `$0FFX`) is set in both; the image needs it ignored (FROZEN_MODEL U4), same for both.

## What is still different, ranked (HYPOTHESIS unless marked)
1. **Loader page vectors are `$0000`.** FACT: `build_loader` creates the 8 KiB loader page zero-filled (`bytearray(0x2000)`), and `final_build.py` sets only `LOADER_PHYS+0x1FFC/D` (reset). So NMI (`$FFFA`) and IRQ/BRK (`$FFFE`) in the loader mapping point to `$0000`. The loader clears `$0000-$02FF` first, so `$0000` holds `BRK`, and BRK vectors to `$0000` again: a silent, black infinite loop that only reset ends. The loader runs roughly 40-50K cycles (my estimate from its loops: RAM clear ~11K, blob copy ~3K, shim copies ~25-35K), more than one video frame (~29.8K cycles); the stock stub dwell is ~2.6K. Whether an NMI or IRQ actually lands depends on what the menu leaves enabled (`$2000.D7`, clock IRQ) and on silicon timing; cvt shows no hit. The fix costs nothing: vectors to an `RTI`, and `$2000=0`, `$4017=$40` as the loader's first writes.
2. **RAM above `$07FF`.** FACT: the loader copies mapper shims to `$0A20-$0F9F`, a VRC table at `$0EB2`, and keeps state at `$0F00-$0F06`, for every title (shim copy is unconditional, even for Bomberman). A9 prints 4 KiB program RAM twice (p.4 block diagram "4K Bytes PROGRAM RAM"; p.15 map `$0000-$0FFF`). But the stock oracle never proves it: `FROZEN_MODEL.md` marks RAM capacity A9-PRINTED only and the upper mirror UNDETERMINED-BY-IMAGE, the round-19 run found 0 writes to `$0F00-$0FFF`, and `docs/BOARD_DIAGNOSTICS.md` lists the `$0800/$0FFF` alias test as never run on a board. If the board really mirrors 2 KiB, the shim window `$0B00-$0BFF` overwrites the blob at `$0300-$03C6` and the per-title index `$03FE` before the jump, which kills every title identically and is invisible to cvt (it models 4 KiB). I rate this lower than I first thought because the datasheet is explicit, but it is cheap to avoid for NROM titles and cheap to test in cvt (Z4).
3. **The blob's NES-specific register writes.** FACT: the stock stub writes none of `$4105`, `$4106`, `$2010`, `$2012-$2017`, `$4101-$4104`, `$4015`, `$4017`, and does not set `$410B` D7 (TSYNEN); the custom blob writes all of them (np2+ sets `$410B|$80`). `$4104=0` may enable the scanline timer (the README says the VT18 timer counts scanlines even with rendering off). None of this has run on silicon in a working form. The np5 attempt to drop `$4101-$4104` broke Alien 3 in cvt, so it was withdrawn; nothing tested the stock-minimal blob (row C below).
4. **Raw NES code has no VT18 preamble.** Stock titles start with their own prologue (`launch_map_240.json`: `a9 c5 8d 1c 41` = `$411C=$C5`, or `78 d8 a0 00 8c 00 20` = SEI CLD LDY #0 STY $2000). Custom titles jump straight into NES code. A stock-format native title (stock stub, no loader) would settle whether raw NES code runs at all after the stock hand-off.
5. **Block layout (np8 test).** Low prior, see above. np8 is a fine row, not a standalone flash.

## One flash, many answers: np_launch9
Full library plus a matrix of Bomberman rows (extra rows if the menu can hold them, otherwise replace the five least valuable titles and say which).

| row | loader | blob | layout | tests |
|---|---|---|---|---|
| A | np6 as flashed | np6 | blocks 2/5 | negative control (expect black) |
| B | hardened (vectors RTI, `$2000=0`, `$4017=$40` first; no RAM writes above `$07FF` for NROM) | np6 | blocks 2/5 | items 1 and 2 |
| C | hardened | stock-stub register set only, TSYNEN off, `JMP ($FFFC)` | blocks 2/5 | item 3 |
| D | hardened | np6 | block 0 (np8) | item 5 |
| E | hardened | stock register set | an intact stock title | control for the loader/blob mechanism |

Stage beacons on rows A-E only (per-row flag, production rows stay silent): a square tone set at loader entry, after RAM clear, after the copies and in the blob just before `$4100`; each held ~0.25 s then replaced. The last tone left sounding says where the CPU stopped. A game's own `$4015` write silences it, so silence after the last tone means the game's init ran.

Reading the result:
- B alive: item 1 and/or 2 was the cause. Ship the hardened loader for all titles. Titles that need mapper shims still use RAM above `$07FF`; if only the NROM titles run, move the shim code and state to `$6000-$7FFF` (IMAGE-PROVEN SRAM, FROZEN_MODEL U7), per-title where the game uses PRG-RAM at the top.
- A and B black, C alive: the NES-specific register writes; bisect them (TSYNEN, `$4101-$4104`, `$4105/$4106`, `$2012-$2017`).
- A, B, C black, D alive: layout. Rule: every custom `$4100` (program, video) pair must be one the stock launch map uses (Z1), PRG and CHR placed in blocks stock demonstrably launches from, capacity checked per block. Do not invent a new bank-switch method.
- All black, E alive: raw NES titles after the stock-style hand-off (item 4); next step is a stock-format native Bomberman through the unmodified stock stub.
- All black, E black: the loader/blob mechanism itself; the beacons say at which stage.

## Possibilities a ROM-vs-ROM comparison cannot show (added 2026-12-12)
A diff against the stock image can only say what the stock launch writes. It cannot say what silicon does when our payload differs from stock in a way stock never exercises. Realism first, then what to do about each.

### Are they realistic?
| possibility | verdict | why |
|---|---|---|
| Raw NES vs cart-native: charset | unlikely as the cause | CHR format is NES-style in stock (238 titles run `$2010=$00`, `FROZEN_MODEL` section 3) and cvt output matches FCEUX. A wrong charset garbles the picture; it does not silence the sound. |
| Raw NES vs cart-native: palette | unlikely as the cause of black + silent | Wrong colours leave sound intact. The RGB values are UNDETERMINED-BY-IMAGE (`FROZEN_MODEL`), so expect colour differences once a game runs. |
| Raw NES vs cart-native: `$2002` / NMI / sprite-0 semantics | realistic, the most plausible form | FACT: raw Bomberman needs two ROM-side patches to run in cvt at all (an NMI `$2002` dummy read; the sprite-0 spin at `$C17C`, `F0 F9` to `EA EA` at PRG `$017E`; `FROZEN_MODEL` section 6). This chip's `$2002.D7` is live and not cleared by a read (U2a), and the sampling point and NMI re-trigger rules (U2b-U2d) were fitted to a handful of stock titles. Any raw wait loop those patches missed spins before the game's sound init: black and silent. |
| Raw NES vs cart-native: start-up state | realistic | Raw NES code assumes NES power-on conventions. Stock titles begin with a VT18 prologue (`launch_map_240.json`: `a9 c5 8d 1c 41`, `78 d8 a0 00 8c 00 20 8c`) and set video/bank registers themselves; the stock stub does not. |
| Cart hardware behaviour A9 does not capture, for a non-stock layout | realistic as a category; not provable by diffing | The stock image has already contradicted A9 several times: IRQVS (A9 says RAM vectors, the image needs ROM vectors), NMI polarity (p.37), the `$4015` D5 note, `$2006` labels, eleven opcodes missing from the printed table, and `$4139/$413F` are undocumented (`FROZEN_MODEL`, `round19/silicon_identity.md`). The custom layout uses combinations stock may never use (relative pages with `$410B` ps 4/5, `$4100` pairs, blocks 6/7, RAM above `$07FF`). Unproven, not shown wrong. |

Bomberman failing as Alien 3 does excludes the mapper shims as the only cause. It does not single these two out over the loader and blob (items 1-3 above): everything shared by all custom titles fits. The matrix below is built to separate them.

### What to do about them: shrink the unproven surface, then measure what is left
**Raw NES vs cart-native.**
- Z6, alternative-model signature match (cvt, no default change). Silicon signature: no nonzero `$4015` write, no `$2001` rendering enable, no NMI taken within 600 frames of the hand-off, for every custom title. Admissible alternatives are only the UNDETERMINED-BY-IMAGE choices already listed in `FROZEN_MODEL` sections 1-3 and `$2002`/NMI timing variants that keep the strict-240 digest unchanged. Report which alternatives reproduce the signature on both Alien 3 and Bomberman. If none does, that is a result: the cause is outside the model (loader, blob, or hardware), not a missing cvt rule.
- Z7, preamble census. For stock titles whose entry prologue is plain NES, trace every `$2010-$201F` and `$4100-$41FF` write from entry to the first NMI or first rendering enable. The constant part is what cart-native titles are built around. Compare with the blob: what stock NES-style titles set that raw ones never will, and what the blob sets that they do not.
- Row G, preamble transplant: Bomberman's reset path is preceded by that stock preamble (small trampoline in free PRG space, or Bomberman repacked into a 32 KiB window to make room).

**Hardware behaviour for a non-stock layout.**
- Z8, layout envelope. From `launch_map_240.json` collect, per stock title: ps, `$410B` (PQ2EN), window size and alignment, the `$4107-$410A` shape, the `$4100` block pair, `$2018`, `$201A`, `$4105`. Mark every custom launch that uses a combination absent from that set as UNPROVEN-LAYOUT. Where possible repack the custom title into a stock-proven shape (for NROM-128, the stock ps >= 5 pattern). This is also the "several blocks" fix: stay inside what stock demonstrably launches.
- Row F, stock-shaped layout: Bomberman repacked to the shape of an actual stock title (same ps, window, alignment, block pair, `$2018/$201A` pattern), through the hardened loader.
- Row P, board probe (loader-resident, reports by beeps; items from `docs/BOARD_DIAGNOSTICS.md`). After the hop it runs read-only checks from RAM code and sounds one high beep per pass, one low beep per fail, then waits for reset:
  - T1 RAM aliasing: `$0000/$0800/$0FFF` against `$1000/$1800/$1FFF`.
  - T2 `$6000/$7000/$7FFF` SRAM write and read-back.
  - T3 block markers: a fixed 16-byte signature read from each 2 MiB block 0-7 through `$4100`, compared with the image's own bytes. This tests blocks 6 and 7 directly.
  - T4 program-bank formula: for each (ps, PQ2EN, group) combination the custom layouts use and for the stock-used ones, read the first bytes of each window and compare with the bytes the formula predicts from the image.
  - T5 video-bank formula: read CHR bytes through `$2006/$2007` for the `$2012-$2017`, `$2018` and `$4100` combinations in use, compared with the image.
  The agent computes expected values from the image file, so the user does nothing except listen.

**Reading the extra rows** (alongside the table above):
- B dead, F alive: the layout envelope. Repack all titles to stock-proven shapes (Z8).
- B dead, G alive: cart-native start-up expectations. Add the transplanted preamble to every title's launch.
- Probe fails a test: that is the hardware fact the A9 tables missed; fix the layout or placement it concerns (RAM above `$07FF` to `$6000-$7FFF`; bank combos to stock shapes).
- Probe silent while beacons show the loader reached its end: the hop works and the probe code is wrong; read the beacons, not the probe.
- Beacons show the hop itself never completes: the probe cannot run. Next step is a hop-free probe inside the menu's own code (block 0, proven to run), reporting by beeps and then waiting for reset.

**Limits.** The probe reports only what it tests. Anything that is not a logic read (flash wait states, analog behaviour, marginal timing) is invisible to it. Rows F and G need the menu to hold more rows: put them on a DIAG page by replacing up to six low-value titles in np_launch9 and name them; that makes np_launch9 a diagnostic image for those rows, while the other titles still benefit from the hardened loader.

## Agent prompt
```
Goal: find why every custom title (Alien 3 MMC3 and Bomberman NROM) black-screens and goes silent on a real VT18 after selection with np_launch3 .. np_launch6, although cvt is green and np6 matches the stock hand-off registers. The original ROM (QSS_RetroGamer_stock_rom.bin) is the only oracle. Deliver zero-flash analysis plus ONE flash image np_launch9.bin that is both a full-library candidate and a diagnostic matrix. Do not change default cvt behaviour; a conservative-model switch may be added for gating only. Label every claim IMAGE-PROVEN / A9-PRINTED / INFERENCE / UNDETERMINED.

Zero-flash steps:
Z1 Stock launch histogram from research/evidence/menu_recovery/launch_map_240.json, all 235 titles: counts of $4100 values (program block = high nibble, video block = low nibble) and vector_page_phys>>21. State which blocks and pairs stock launches from (especially 6, 7 and video block 7) and whether the custom $4100 values (loader $77, np6 Bomberman $25, every custom title) occur in that set.
Z2 Interrupts and timing during the hand-off: in cvt, for a stock title and for np6, from RAM-stub entry to the first game opcode fetch log cycle count, $2000, $4017, the I flag at stub entry, and every NMI/IRQ/BRK taken (vector, PC). Report the loader's duration in cycles versus stock's. Confirm what the loader page holds at $FFFA/$FFFB and $FFFE/$FFFF (build_loader zero-fills them).
Z3 RAM footprint of the oracle: from the strict-3600 run of the 240 image, the highest RAM address written and read, and per-page counts for $0800-$0FFF plus reads of $1000-$1FFF. If it never writes >= $0800, record "RAM above $07FF is IMAGE-UNPROVEN".
Z4 Conservative-model sweep, gate only: add a build-time switch making CPU RAM 2 KiB mirrored (address & 0x7FF). Run the strict-240 digest (must be unchanged; if it changes, report which titles, because that proves RAM above $07FF) and the custom survey on np_launch6. Report whether np6 fails under it and where.
Z5 Custom launch footprint: list every RAM address the loader, blob and shims write above $07FF, and every register write the custom launch makes that the stock stub never makes (extend tools/hw_contract_check.py output).
Z6 Alternative-model signature match (gate only, default cvt behaviour unchanged). Silicon signature for np6 on Alien 3 and Bomberman: no nonzero $4015 write, no $2001 rendering enable, no NMI within 600 frames of the hand-off. Candidate alternatives: only the UNDETERMINED-BY-IMAGE choices in docs/FROZEN_MODEL.md sections 1-3 and $2002/NMI/sprite-0 timing variants that keep the strict-240 digest unchanged. Report which alternatives reproduce the signature on both titles; if none does, say so explicitly.
Z7 Preamble census: for stock titles whose entry prologue (launch_map_240.json) is plain NES, trace every $2010-$201F and $4100-$41FF write from entry to the first NMI or first rendering enable. Give the union, the constant part, and the diff against the np6 blob in both directions.
Z8 Layout envelope: from launch_map_240.json compute for each stock title ps, $410B (PQ2EN), window size and alignment, the $4107-$410A shape, the $4100 pair, $2018, $201A, $4105. Mark every custom launch using a combination absent from that set as UNPROVEN-LAYOUT and, where possible, propose the stock-proven shape to repack it into.

Build np_launch9.bin from np_launch6.bin with a new tools/custom_nes/build_launch_matrix.py; library unchanged; print SHA-256 and a changed-range manifest:
L1 Loader hardening for ALL titles: first instructions SEI, CLD, LDA #0, STA $2000, STA $2001, LDA #$40, STA $4017; set the loader page NMI/IRQ vectors ($FFFA, $FFFE) to an RTI.
L2 No RAM writes above $07FF for titles that need no mapper shim (NROM and similar: Bomberman, Excitebike, Lode Runner, SMB1 ...): per-title flag, shims copied only for the mapper the title uses. Stay inside the loader page budget. cvt: frames identical to np6 for all 31 titles.
L3 Matrix rows A-E as in the table of np_launch6_blackscreen_research_2026-12-11.md: A np6 chain unchanged (keep the old loader routine), B hardened loader + np6 blob, C hardened loader + blob cut to the stock stub register set (no $4105/$4106/$2010-$2017/$4101-$4104/$4015/$4017/$411E, TSYNEN off) + JMP ($FFFC), D = B with Bomberman in block 0 (np_launch8 layout), E an intact stock title (find one, e.g. Fairy's Treasure ID 29) launched through the hardened loader with the stock registers and vector read. F Bomberman repacked to the layout shape of an actual stock title (same ps, window size, alignment, block pair, $2018/$201A pattern), through the hardened loader. G = B plus the Z7 stock preamble run before the game's reset code (trampoline in free PRG space, or repack into a 32 KiB window to make room). P board probe, see L5. Put F, G and P on a DIAG page by replacing at most six low-value titles; name them in the report. Row titles must name the variant.
L4 Stage beacons on rows A-E only (per-row flag): square tone via $4015/$4000/$4002/$4003 at loader entry, after RAM clear, after copies, in the blob just before the $4100 write; each ~0.25 s then replaced; if the budget is short keep entry, after copies and before $4100. Document what each stuck tone means. Beacons also on rows F and G.
L5 Board probe row P, loader-resident, code run from RAM, read-only, expected values computed from the image file. T1 RAM aliasing: $0000/$0800/$0FFF vs $1000/$1800/$1FFF. T2 $6000/$7000/$7FFF write and read-back. T3 a 16-byte signature read from each 2 MiB block 0-7 via $4100 vs the image bytes. T4 program-bank formula: for every (ps, PQ2EN, group) combination used by the custom layouts and by stock, the first bytes of each window vs the formula's prediction. T5 video-bank formula: CHR bytes read through $2006/$2007 for the $2012-$2017, $2018, $4100 combinations in use vs the image. Report by beeps (high = pass, low = fail, fixed order T1..T5), then wait for reset. Put the probe in the free part of the loader page (after the per-game routines, before $FFFA) and keep the RTI vectors from L1.
Gates: cvt launches every row and all 31 titles, frame-identical to np6 apart from the beacon sound; preflash_check and hw_contract_check PASS; strict-240 digest unchanged; no .bin other than np_launch9.bin modified. Add np_launch9 to hw_observations.json as UNTESTED. Report per row what alive / black / sound-stuck would mean.
```
