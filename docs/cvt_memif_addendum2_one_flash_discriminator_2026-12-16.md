# Addendum 2 — settle the undetermined items with one flash (2026-12-16)

Follows `cvt_memif_addendum_hw_falsification_2026-12-16.md` and the agent's report (commit f941d785, candidate `002a4a07…`). Evidence labels and the no-validation-by-fitting rule from the original prompt still apply. Verify every statement against the cited source before relying on it.

## 1. Corrections to the working picture

1. **np9's T1 is a real alias test.** `tools/custom_nes/probe_gen.py` at `41536991`, `t1()`: write `$5A→$0000`, `$A5→$0800`, `$3C→$0FFF`; read all three back; then require `$1000/$1800/$1FFF` to differ from the written values. Any 1 KiB or 2 KiB mirror of `$0000–$0FFF` fails it. The pass beep is `$4000=$BF` (volume 15), the fail beep `$20` (volume 0); measured RMS for T1 is 0.0060 against 0.0008 for the two fail beeps (about 7×), with T4/T5 passes at 0.0065–0.0069 (`docs/np_launch9_hardware_findings_2026-12-12.md` §2). The np9 probe has no separate "alive" beep, so beep 1 is T1. Treat T1 PASS as strong unless the probe provably did not run as written.
2. **Page `$08` is stock-proven.** The stock writes all 256 bytes of `$0800–$08FF` (BITHA id 124, plus 2 bytes from three other titles) and reads 69 addresses in it (`docs/cvt_memif_inventory_2026-12-15.md`). `1dd2cd8b` kept its parameters and slot in `$08C0–$08CF`. "Upper RAM is unproven" therefore cannot explain `1dd2cd8b`; only an alias or a non-RAM cause can.
3. **np9's shim-row failures are not RAM evidence.** They have a documented, independent cause (the UxROM shim never adds the group base; MMC1/CNROM/VRC were on the audit list). Do not use them as a discriminator.
4. **np9's T2 and T3 failed on hardware and were never re-measured.** T3 reads 16 bytes at `$E800` through `$4100` for each of the 8 blocks and compares them with the image: a direct flash-read-through-the-console check. The np9 doc calls it "real or a false fail"; no later image has produced a P1 result because probe rows launched Alien 3. Until one does, flash-read integrity at console speed is open, not cleared.
5. **Possible misattribution in the inventory.** `docs/cvt_memif_inventory_2026-12-15.md` cites A9 p.10 ("`$4105&0x80` isn't 0: `$0000-$0FFF` and `$1000-$1FFF` exchange") as a CPU-RAM decode fact. p.10 is the *Video Memory Bank Mapping* page and the note sits under the PPU address cases, so it reads as the pattern-table half swap. Re-read it in context and correct the CPU rows if it is PPU-only. A9 p.7 draws program memory as `000H–7FFH` "Zero page stack" only; p.2 says the 4K program RAM "will be the zero page RAM, STACK and some memory of CPU"; p.15 draws `$0000–$0FFF` RAM and `$1000–$1FFF` "RAM (Mapping)". The printed sheet does not settle `$0800–$0FFF`.
6. **The loaders differ in more ways than the slot address.** Compare `loader_v2.py` at `41536991` (np9, works) and at `e6ff4fd3` (d79e78bf, fails): the slot is saved at `$0F18` instead of `$03FE`; page 3 is cleared; `$0F00–$0FFF` is cleared; a new `LDA $F200,X / STA $0F0C` K-byte load is added; about 28 extra shim-state stores are added; the main code is longer. Every one of those is a suspect, not only the alias. For library rows 0–28 the agent reports menu code, descriptors, dispatch tables and routines as byte-identical to np9; confirm this with a **whole-image** diff (the earlier diff covered only `$060000–$080000`). If it holds, the "new descriptors" data-side explanation is weak for rows 0–28, since those rows also went to Alien 3.
7. **A context-dependent decode would reconcile everything.** Loader code runs with whatever register state the stock menu left; T1 runs after the launch blob has programmed `$4100–$410B/$411C/$2018/$201A`. If the board decodes `$0800–$0FFF` differently in those two states, T1 PASS and the d79/1dd2 failures are all true. cvt currently models one static decode, so the matrix cannot represent this. Treat it as a hypothesis to test, not a finding.

## 2. Task A — loader-resident diagnostics (diagnostic image only, all rows)

Goal: any single launch attempt of any row, even one that ends in Alien 3, returns enough bits to separate (a) data side, (b) RAM alias/persistence in the loader's context, (c) flash read integrity, (d) something after dispatch. Beep encoding follows the np9 convention (loud = pass, silent = fail), fixed order, pitches distinct from the existing stage beacons and B1/B2. Do not change the launch path except to add the tests. Measure the main-code budget first; if the tests do not fit in `0x840`, place them in free loader-page space and `JSR` to them.

- **B1/B2 (done):** slot at entry, slot at dispatch.
- **B3 — persistence and alias map in the loader's own context.** Immediately after entry, write a unique sentinel at offset `$CE` of each upper page (`$08CE … $0FCE`, value `$A5 ^ page`) and one at `$03FC`. Read them back at once (baseline: "stored"), then run the loader's real clear sequence, then read all of them again. Emit 8 beeps, one per upper page, loud if the sentinel survived the clears, silent if not; emit one extra beep for the immediate baseline (all stored). Which pages die tells the alias structure directly (for example pages `$08–$0F` all die ⇒ 2 KiB mirror; only `$0F` dies ⇒ the falsified page-`$0F` model; none die ⇒ the clears do not reach upper RAM).
- **B4 — flash integrity at console speed.** Compute an 8-bit sum and XOR (or CRC-8) over the loader main code `$E000–$E83F` and over `$E840–$F24F` (dispatch tables, routines, K and mask tables), compare with constants baked in at build time, one beep per region.
- **B5 — probe context (add to P1, runs after the register plate):** the same sentinel/clear test (`T1b`), so a difference between loader context and probe context becomes visible. Report it with the existing T-beep protocol.

## 3. Task B — make cvt predict the new beeps

For each variant in the matrix (`full4k`, `mirror2k`, `mirror1k` as degenerate, open-upper, stock-pages-only, page0f) and for one new variant, **context-dependent decode** (`mirror2k` while the stock menu's register state holds, `full4k` after the blob's plate), run the diagnostic image in cvt and write the predicted B1–B5 beep pattern into `docs/cvt_memif_predictions_2026-12-16.md` **before** the flash. Add a decoder table: pattern → which hypotheses survive. Do not add a variant solely because it fits one observation; each needs a stated mechanism and a register or address condition.

## 4. Task C — doc hygiene

- Fix the inventory's p.10 attribution if confirmed (§1.5).
- Record np9 T2/T3 as "fail, unresolved" in the observation table, not just T1.
- Replace "np9 slot flow restored" wording for `e6c58c13` with the actual differences (§1.6).
- Run the whole-image np9↔np11 diff (§1.6) and attach it.

## 5. Reading the result (include in the session sheet)

- B1 silent ⇒ `$0207` is already 0 at loader entry: data side or menu copy; stop RAM theories.
- B1 loud, B2 silent, B3 shows dead upper pages ⇒ alias in the loader's context; B3 gives the map; use it to place state.
- B1 loud, B2 silent, B3 all survive ⇒ the slot is lost by something else in the loader (page-3 clear, K-byte step, code size): bisect those.
- B4 silent ⇒ flash read integrity at console speed; stop software changes, check the read path.
- B5 differs from B3 ⇒ context-dependent decode.
- All loud and the game still wrong ⇒ the fault is after dispatch.
