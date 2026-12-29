# np_final fixes before the next flash: agent prompt (2026-12-19)

You are working in the `gb_emu` repo (GitLab `richard.george/gb_emu`, branch `main`).
Head at the time of writing: `a3e7ba9b`. Do **not** flash, and do not claim anything about hardware that is not in
the HW-OBSERVED corpus. The goal is one flash-ready 29-game image that I can flash once, with the fewest unproven
bytes. A reviewer read the commits, layout/release JSON, gate scripts and the heads of the preflight files only.
**The reviewer could not open any `.bin`, `np_final.diff.json` or the preflight bodies.** Verify each claim below
yourself first, and tell me plainly if one is wrong.

## 0. Ground rules

- Oracles. (1) Behavioural: stock `QSS_RetroGamer_stock_rom.bin` (SHA-256 `69981acb218a87f1d8586002c754dd29554bf6e454107af3784ac382a6853f08`).
  (2) Hardware: **`95197d62`** (`custom_rom/np_launch11.bin`, sha `95197d62ec444fde97986d7b86da4939cf6bc1c493ae84192e16517c4404d166`),
  the last image flashed and observed on the board (user report 2026-12-16, `research/evidence/hw_observations.json`, `addendum3_2026_12_16`).
  Its loader, boot, menu and launch path worked. Row outcomes: working = Alien 3, Batman, Bomberman (plus its control variants), SMB1, SMB3, Solar Wars;
  failing = Tetris and Dragon Warrior black, Chip n Dale 2 and Contra GS garbled, and the eight CHR-RAM rows garbled/black; **not reported (unknown, not "pass")** = Captain Tsubasa II, Chessmaster, Excitebike, He-Man, Lode Runner, Mighty Final Fight, Nightshade, Ninja Gaiden, Punch-Out, Rampage, River City Ransom.
  `np_final*` has no hardware row in the corpus yet. If the user flashes any `np_final*` image and reports results, record them in `hw_observations.json` (sha, date, per-row outcome, `source=user`) and add them to the calibration set in task G. Never infer a hardware result.
  Stock 240/240 and strict digest
  `1d5ee0d12a06573f71ea4f32ef7fc2270588d3923fbaf9c9a8a5383519bb48c3` must stay unchanged. Do not edit cvt behaviour to make a gate pass.
- HW-OBSERVED on `95197d62`: launch path works with slot/params/blob/dispatch below `$0800`; upper RAM `$0800-$0FFF` is not independent RAM;
  Alien 3, Batman, Bomberman, SMB1, SMB3, Solar Wars work; MMC1 CHR-ROM, VRC2b and all eight CHR-RAM titles failed;
  T6a/T6b (CHR-RAM writes via VRWB/IVRCH) FAIL. The VT18 manual (A9 p.10/13/51) describes `$2018` VRWB as video address bits, not a write enable.
- **Writable-CHR (VRWB nonzero) must not appear in any flash candidate.** `np_final_dynamic.bin` and the dynamic `marie.bin` are comparison images only.
- Do not touch: reset/boot code, loader main core (`0xE7E000` page except per-game data), menu code/art, or the rows of the six T0 titles
  (Alien 3, Batman, Bomberman, Solar Wars, SMB1, and SMB3's *proven* bytes) except where a task below says so.
- Evidence tiers in every table: T0 seen working with these bytes; T1 same mechanism as T0; T2 unproven mechanism; T3 depends on unvalidated hardware behaviour.
  Gates never upgrade a tier.
- Make one commit per task (A, B, C, D, G) so each diff is reviewable.
- **Do task G first.** It changes cvt's defaults, so every gate run in A-E must use the new hardware-faithful profile.
  Results taken under the old optimistic defaults (including the existing `np_final*.preflight.json` and `marie.preflight.json`) are superseded and must be regenerated.

## A. Chessmaster reset leaks: NOP patch may not be taking effect

Claim to verify. `np_final.layout.json` declares slot 7 patch `offset 131051`, old `eeff9feeffbfeeffdfeeffff`, new twelve `ea`
("Chessmaster MMC1 reset RMWs -> NOP"), and `release.json` says "RMW reset leaks NOPed". Yet
`np_final.preflight.json`, `np_final_dynamic.preflight.json` and `custom_rom/bin/marie.preflight.json` all still list, under both `full4k` and `mirror2k`:

`CHESSMASTER FLASH-WRITE (4 items) ['$9FFF:$11:...', '$BFFF:$C1:...', '$DFFF:$61:...', '$FFFF:$C1:...']`

and Chessmaster also lists `$2016=$11` and `$4102=$61` as register-write values. Those match `$9FFF` and `$DFFF` forwarded through the
`$8000+` legacy forwarding. Chip n Dale 2, Bionic and Dragon Warrior show no FLASH-WRITE class, so their NOPs work.

Do:
1. Read bytes at slot 7 PRG offset 131051 in `np_final.bin` and confirm twelve `$EA`.
2. Run cvt on record 7 and print the **PC, bank state and instruction** of the first write to each of `$9FFF/$BFFF/$DFFF/$FFFF`.
3. If a second copy of the sequence exists (another bank, or a copy reached after a bank switch), extend `patch_leaks` to cover every instance. Scan the whole Chessmaster PRG for `EE xx 9F/BF/DF/FF` and `$8000+` RMW opcodes (`INC/DEC/ASL/LSR/ROL/ROR abs` with address >= `$8000`), not only the one site.
4. Re-run the 1200-frame footprint for **all shim titles** and make "zero `$8000+` writes outside shim helpers" a **hard gate** in `preflash_gate.py`
   (fail, not a RISK label), with an allowlist only for Solar Wars' hardware-proven `$8000/$8001` CNROM shim.
5. Update `layout.json` `prg_patches`, `release.json` and the recipes doc. If the NOP was correct and the writes come from somewhere else, say exactly where.

## B. Marie boot screen: make it reproducible, on the right base

Claim to verify. Commit `78ec703f` replaced the old np_launch3-based `custom_rom/bin/marie.bin` with an image whose layout says
`chr_mode: dynamic` (i.e. `build_np_final.py --dynamic-chr --out ...` plus a boot-art swap). Nothing committed produces it:
`build_np_final.py` has no boot-art step, `boot_variants.py` still builds from `np_launch3.bin` and would overwrite `marie.bin`, and the source PNGs are not in the tree.
Its preflight adds new classes on every row: `FLASH-READ-PAGE-1K` (pages 978 onward, which is the `0x0F4000-0x0FE000` band atlas) and a new `VIDEO-BANK-STATE` (`000000C600F4F1F2F3E8EA100000`), 325 excursion classes vs 308 for `np_final_dynamic`.

Do:
1. Add `tools/custom_nes/build_boot_variant.py --base custom_rom/np_final.bin --png <png> --out <bin>` using `build_marius_boot.apply`. Locate `apply` and `GROUPS` first (`out/` or `tools/preflash/verify_flash.py`).
2. **Assert** that the set of differing bytes vs the base is a subset of boot-asset group B. List the ranges: band atlases `0x0F4000-0x0FE000`,
   nametable/attribute RLE from `0x06A000`, scanline table `0x06E000`, palettes `0x06E002-0x06E082`, and the single byte `0x068094`.
   Also assert the loader page `0xE7E000-0xE80000`, template page `0xE00000-0xE02000`, all game payloads, the menu region and the reset vector are byte-identical.
   Explain what `0x068094` is (code or data) and why changing it is safe. If it is code in the boot path, say so.
3. Compare the boot-screen video state (`$2012-$2017`, `$2018`, `$4100`, scanline-table use) against what the **boot screen of `95197d62`** (HW-seen) used.
   The new art should differ in data only, not in video configuration. If the new tuple `C6 00 F4 F1 F2 F3 E8 EA` differs from the proven one, say which registers differ and whether they can be made identical.
4. Write `np_final.diff.json`-style output vs `np_final.bin` for the variant. Regenerate its layout, preflight and release JSON with `chr_mode: snapshot`.
5. Change `boot_variants.py` so it can never overwrite `custom_rom/bin/marie.bin` (or any file whose layout schema is `np_final`). Rename the old outputs `*_np_launch3.bin` or delete them.
6. Commit the PNG source (or the exact script input) under `custom_rom/` so the build is reproducible. If PNGs are deliberately kept out of the tree, store their SHA-256 and say where they live.

## C. Restore discrimination and protect the one proven game that changed

1. **Experiment rows.** Re-add, behind the 29 regular rows, behind a flag `--with-experiments` that is **on for the flash candidate**:
   - `EXP MMC1 APERTURE TETRIS` and `EXP VRC APERTURE CONTRA GS` (restore `full_mmc1_aperture`, `experiment_layouts` and the VRC aperture block from commit `d112e725`; slots 29 and 31 already exist in the 37-slot loader page).
   - One `EXP` row for any other T2 mechanism worth discriminating (Dragon Warrior and Chessmaster share the MMC1 shim, so a pass or fail of Tetris vs its EXP twin already splits direct vs aperture).
   Keep their tiers T2, and keep the flash-2 decision table in `release.json`.
2. **SMB3 (a title seen working on `95197d62`) now carries the `$F819 -> JSR $E262` split cave (fixes a six-scanline status-bar offset in cvt).**
   Preferred: keep the `95197d62` SMB3 bytes in the regular row (T0) and put the cave only in an `EXP SMB3 STATUSBAR` row, if there is free flash for a second SMB3 payload copy. Measure that first.
   If there is no space, revert SMB3 to the `95197d62` bytes and record the cosmetic cost. Rule: do not modify a T0 title for a cosmetic difference.
3. **Re-tier Mighty Final Fight to T2.** Its new `$FD7C` latch/reload cave has never been on the board.
4. If any of this changes `np_final.bin`, the SHA changes. Re-run every gate (section E) on the new SHA and update `release.json`, `layout.json`, `diff.json`, `preflight.json`.

## D. Prevent shipping the wrong image again

1. Add a release check (in `preflash_gate.py` or a new `flash_candidate_gate.py`) that **fails** when a candidate image has any regular row with `$2018` low bits nonzero, `$4105.D5` set, or `chr_mode != snapshot`.
   Allow it only with an explicit `--allow-dynamic-chr` that stamps the report "COMPARISON IMAGE, NOT A FLASH CANDIDATE".
2. Make `launch_identity_gate.py` fail, not `continue`, when a menu row has no entry in `exp` (it currently skips rows not in the expected map). Print `checked/menu_rows` using the menu table count.
3. (Moved to task G: the no-writable-CHR model becomes a cvt default, not an extra run.)
4. In `release.json` for dynamic/marie images, add `"flash_candidate": false` and the reason.

## G. Make cvt hardware-faithful by default (do this first)

Problem. cvt's defaults are optimistic, and the hardware-fault models are opt-in switches someone has to remember.
`np_final_dynamic.bin` and `marie.bin` got `GO` because default cvt gives a writable 8 KiB CHR window when `$2018` VRWB is nonzero, which the board does not have (`--no-external-chr-ram`, G4, is off by default). The preflash gate's two models (`full4k`, `mirror2k`) differ only in upper-RAM decode and never exercise G4.

1. **Inventory every cvt option that restricts the model toward observed hardware or flags a hardware-fault condition.** Start from `cvt/bench/gameplay_survey.cpp` and `cvt/src/machine_bus.hpp`. Known so far:
   `--no-external-chr-ram` (G4, `set_no_external_chr_ram`), `--ram-mirror-0800` / `--ram-decode mirror2k`, `--strict-aperture` (G1),
   `--no-runtime-direct-bank` (G3, `set_runtime_bank_lock`), `--sram-mode a9|none|2k|4k|8k` (default `a9`), `ram_page0f_alias_07_`, `aperture_d5_from_write_`, `--ext-window`, plus the preflash gate's own variants.
   Find any others by searching for setters and flags. For each, read what `research/evidence/hw_observations.json` says it reproduced (for example G1 "flags only Bionic Commando", G3 "UNDETERMINED", G4 "fails Bionic and Battle Chess").
2. **Classify each switch, with measurements, not assumptions.**
   - **Make it default** when (i) a hardware observation supports it (hw_observations.json, probe results T1/T2/T6, the `95197d62` run) **and** (ii) the stock oracle is unchanged under it: stock 240/240 and strict digest `1d5ee0d1…` (`research/evidence/memif_stock_mirror2k_digest_2026-12-16.json` already shows mirror2k leaves the digest unchanged). Expected defaults: G4 no-external-chr-ram (the stock never sets VRWB or `$4105.D5`; confirm), mirror2k upper-RAM decode (T1 FAIL: upper RAM is not independent), and G1 if it only flags and leaves the stock unchanged.
   - **Keep opt-in but run as an extra, reported column** when it fails (ii) or hardware support is UNDETERMINED. G3 is the likely case: 28 stock titles write `$2012-$2017`/`$4107/$4108` directly after launch, so it will probably break the stock. Measure and record, do not guess.
   - Check `--sram-mode` against T2 (ext SRAM `$6000-$7FFF` is real 8 KiB RAM with FWEN=0) and set the default to what matches the board.
3. **Implement.** Flip the defaults in `machine_bus`, `gameplay_survey`, `preflash_gate` and every API the tests use. Keep the optimistic behaviour reachable with explicit opposite flags (`--allow-external-chr-ram`, `--ram-decode full4k`) for diagnostics; do not delete it.
   Introduce one named, versioned `hw_profile` that lists the active switches. Print it in every tool header and write it into `preflight.json`, `release.json` and `layout.json` as `cvt_profile`.
   Gates refuse `GO` when the run's profile is not the default, unless `--profile optimistic` is passed, which stamps the output "NOT A FLASH GATE".
4. **Tests.** ctest cases that rely on the writable CHR window or full4k RAM must pass the explicit opposite flag. Do not weaken or delete assertions. Add tests: (a) a default machine has no writable CHR window and VRWB nonzero behaves as G4; (b) default upper RAM mirrors; (c) stock 240/240 and the strict digest are unchanged under the new defaults.
   If flipping a default changes a stock result, stop and report. Do not "fix" cvt to compensate.
5. **Hardware calibration gate, using `95197d62` as the hardware oracle.** Add `tools/bench/hw_calibration_gate.py`. It runs cvt on `custom_rom/np_launch11.bin` (verify the sha is `95197d62…`) under the default profile and compares each row with the board outcome in `hw_observations.json`: known-working rows must pass (Alien 3, Batman, Bomberman and its control variants, SMB1, SMB3, Solar Wars), and known-failing rows must fail in the observed class (Tetris/Dragon Warrior black, Chip n Dale 2 garbled, Contra GS garbled, the eight CHR-RAM rows garbled/black). Also replay the earlier all-Alien images (upper-RAM launch state) as failing cases.
   The eleven unreported rows are **not calibrated**: report them as "no hardware data", never as passing.
   Print a table. Any known-failing row that cvt still passes is a **declared blind spot**: list it in `release.json`, never call it verified, and say so in the report.
   `preflash_gate.py` must require this calibration to PASS (blind spots allowed only when declared) before it can say GO.
6. **Gate wiring.** `preflash_gate.py` runs every variant under the default profile. Keep `full4k` as an extra optimistic column that is informational, not blocking.
7. **Acceptance.** With the new defaults, `np_final_dynamic.bin` and the dynamic `marie.bin` must produce NO-GO (or a hard FAIL) on the eight CHR-RAM rows (Battle Chess and Indiana Jones black or one-colour, others losing colours as on 12-17). The `np_final.bin` snapshot rows must be evaluated as snapshot rows. Show both outputs.
8. **Detectors for fault conditions that are not switches yet.** Add hard-fail checks in cvt or the gate for: any write that sets `$410B.D3` FWEN=1; any launch state (slot `$03FE`, params `$03F0-$03FF`, blob `$0300`, dispatch `$03EA/$03EB`) outside `$0000-$07FF`; `$8000+` writes outside shim helpers (task A4); nonzero VRWB low bits or `$4105.D5` in a regular row (task D1).

## E. Gates to run on the final flash candidate

On the final image (and on each boot-art variant): `verify_bin_independent.py`, `launch_identity_gate.py`, `launch_contract_gate.py`,
`launch_slot_alias_gate.py` (29/29 or N/N for **both** `full4k` and `mirror2k`), `preflash_gate.py --skip-stock-fills --jobs 8`,
`ctest --test-dir cvt/build` (35/35 or more), stock 240/240 and strict digest, and `hw_calibration_gate.py`. All of these under the default `hw_profile` from task G, with the profile stamped in each output.
Also produce the byte diff vs `np_launch11.bin` (`95197d62`) split into categories. State explicitly which categories are boot/loader/menu bytes (target: only the four beacon-gate immediates and per-game data) and which are boot-art bytes.

## F. Docs

- Fix `docs/np_final_recipes_2026-12-17.md` section 4: tier counts are T0=5, T1=10 (after MFF -> T2) or as changed by C, T2/T3 accordingly, and must sum to the row count.
- Fix the 41,954 / 41,994 mismatch, and record the final byte-diff number.
- Add a "flash checklist" at the end: sha256 of the file, programmer readback compared to that sha, and which rows to play first (T0 rows, then each T2 row and its EXP twin).

## Deliverables and report

1. Commits per task, plus the final image(s) and sidecars.
2. A report with: for A the PC/instruction of the surviving writes and the fix; for B the changed-byte range table and the video-state comparison; for C the final row list with tiers; for D the new failing conditions demonstrated on `np_final_dynamic.bin`; for G the switch inventory table (switch, hardware evidence, stock digest result, default or opt-in), the calibration table with declared blind spots, and the NO-GO output for the dynamic images; for E every gate result with SHA and `cvt_profile`; remaining unproven items.
3. Say plainly what is still T2/T3 and which games I should expect to fail.
