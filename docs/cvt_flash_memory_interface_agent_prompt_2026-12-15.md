# cvt: Spansion flash + memory-interface model — agent prompt (2026-12-15)

You are extending `cvt/`, the C++ VT18 emulator in this repo (machine model `vt18-240`). The goal is to **stop flashing custom images to find out whether they work**. The user can flash only rarely (the flash IC is soldered in and fragile), will not do hardware analysis, and has now burned several flashes on failures that cvt called "pass".

cvt is **not** a general emulator. It is a software model of one gaming platform: a VT18 console running one stock 240-in-1 image. Anything that does not help predict what that board does with that stock image, or with a custom image, is out of scope.

## 0. Rules that override everything below

1. **Oracles, in order of authority**
   - (a) The stock image `QSS_RetroGamer_stock_rom.bin` (SHA-256 `69981acb218a87f1d8586002c754dd29554bf6e454107af3784ac382a6853f08`). It is hardware-proven good. cvt must stay 240/240, 0 faults, 0 flags.
   - (b) The hardware observations of custom images in §4 (`research/evidence/hw_observations.json` and `docs/np_launch*`). These are calibration data: they tell you where cvt is *wrong*.
   - (c) The datasheets (VT18 "A9" and `docs/S29GL512N.PDF`). They are priors only. A printed datasheet statement is not proof of what this board does.
2. **FROZEN_MODEL.md rules apply.** Read `docs/FROZEN_MODEL.md` first. One model, no per-title switches. A cvt change is accepted only if the stock is 240/240 and the capture digest equals `baseline/CURRENT_DIGEST` (`1d5ee0d12a06573f71ea4f32ef7fc2270588d3923fbaf9c9a8a5383519bb48c3`). If a commit has to move the capture, update `CURRENT_DIGEST` and `full240_strict_3600.json` together and justify it. Behaviour the stock does not exercise is UNDETERMINED: warn, do not guess.
3. **A hypothesis that moves the stock digest is refuted, not adopted.** The stock runs on the real board, so any model variant that changes the stock's behaviour is wrong by construction.
4. **No validation by fitting.** A parameter tuned to reproduce observation X is only *consistent with* X. Fit on a subset, predict the held-out rows, and write predictions down **before** the hardware result is known (see §7, pre-registration). Use the evidence labels `A9-PRINTED`, `FLASH-PRINTED`, `IMAGE-PROVEN`, `HW-OBSERVED`, `CVT-MEASURED`, `INFERENCE`, `UNDETERMINED`, and add `CONSISTENT-WITH` for fit-only results.
5. **Do not trust gates that compare cvt with the image itself.** The launch identity gate compares cvt's observed slot with the image's own tables, so it is blind to cvt-versus-board divergence. `dd40e286`, `bed3a20c` and `d79e78bf` all passed it and all failed on hardware. Every new gate must be able to *fail on a known hardware failure*.
6. **Say what you cannot model.** "UNDETERMINED, here is the single cheapest observation that would settle it" is a good result. A confident guess is a bad one.

## 1. Read first (do not skip, do not skim)

- `docs/FROZEN_MODEL.md`, `docs/BOARD_DIAGNOSTICS.md`, `research/evidence/frozen_model/exercised_set.json` (+ the `*.md` next to it), `research/evidence/a9_legacy/lane_a/a9a_hardware.json`.
- `docs/np_launch9_hardware_findings_2026-12-12.md` (the np9 matrix), `docs/np11_restore_np9_slotflow_2026-12-15.md`, `docs/np11_slot_from_row_2026-12-15.md` (withdrawn), and the other `docs/np11_*` / `np_launch11_*` files.
- `research/evidence/hw_observations.json` (765 lines; read all of it).
- Source: `cvt/src/machine_bus.{cpp,hpp}` (the bus; `MachineBus::write` has a `CVT_LAUNCH_LOG` debug log), `program_memory.{cpp,hpp}` (A9 banking, `normal_sources` decoder), `cpu6502.*`, `ppu.*`, `rom_image.*`, `bench/gameplay_survey.cpp` (`--handoff-log`, `CVT_START_HOLD`, `CVT_ROW_SETTLE`), `tools/bench/check_model_surface.py`, `tools/custom_nes/mapper_shim.py`, `tools/custom_nes/loader_v2.py`, the launch identity/contract gates, and the programmer tool behind `gb_write`.
- Datasheets:
  - VT18/A9 text: `research/evidence/menus/campaign5/lane_4/pdf_text/pNN.txt`. Known pages: p.2/p.4 (4K program RAM, 2K video RAM), p.15 (`$6000–$7FFF` "Extension RAM area"), p.27 (with FWEN=0, writes to `$6000–$7FFF` do not assert XRWB), p.28 (with `$410D` D3:D0=`$A` external SRAM is unavailable). Read the whole memory-map and bank-register sections, not only these.
  - Flash: `docs/S29GL512N.PDF` is the Spansion S29GLxxxN MirrorBit family sheet (110 pages). Known pages: p.18 (power-up and RESET# put the device in array-read mode), p.53 (power-up write inhibit), p.76 (x8 command table). Read the command-definition, status (DQ7/DQ6/DQ5), CFI/auto-select, timing, BYTE#/WP#/ACC and sector-map sections.
- Verify every number in this prompt against its source. Some come from my notes of the repo and are marked *unverified*.

## 2. Design: two tiers plus a robust gate

**Tier 1 — Footprint envelope (model-free; build this first).** For any image/row, record exactly what the CPU and PPU touch, and compare against what the stock (and hardware-good custom runs) touched. Anything outside that envelope is *unproven behaviour*. This needs no theory of the hardware and is the cheapest way to catch the failures so far.

**Tier 2 — Mechanism models (hypothesis lattice).** Parametrised, named model variants for the memory interface and the flash. Each variant must still pass the stock bit-exactly. Run every variant against every hardware observation. Variants that contradict an observation are eliminated. Survivors stay. If more than one survives, the output is the discriminating test, not a pick.

**Robust pre-flash gate.** A candidate image passes only if it (1) stays inside the proven envelope or lists each excursion with a label, and (2) launches correctly under the default model **and every surviving variant**, and (3) is insensitive to power-up RAM contents (§3.3). Every excursion that cannot be resolved is printed as a flash risk, in plain words.

## 3. Work packages (stage commits; one doc per package in `docs/`)

### WP0 — Inventory (no code changes)

Write `docs/cvt_memif_inventory_2026-12-xx.md`: for every CPU address range in `$0000–$FFFF` and every PPU address range, what `machine_bus`/`program_memory`/`ppu` currently does, the evidence label, and which accesses the stock exercises (counts and **exact address sets**).

Specific questions to answer:
- `exercised_set.json` has `cpu_ram_above_07ff: {read: 256, write: 256}`, and the total `cpu_ram_read/write` is `2304`. Note that 2304 = 2048 + 256 (*unverified coincidence*). Find out whether these are distinct addresses or accesses, and **which** 256 addresses above `$07FF` the stock touches (one page? which?). Everything else in `$0800–$0FFF` is then proven by nothing. FROZEN_MODEL marks the RAM capacity `A9-PRINTED p.4`, not `IMAGE-PROVEN`.
- `$1000–$1FFF`: modelled as `address & 0x0FFF`; the stock read 101 addresses there and wrote none.
- Ext RAM `$6000–$7FFF`: IMAGE-PROVEN present (U7); 133 read / 137 write addresses. Note which ones.
- Flash: the path is read-only in cvt. Writes to flash space, aliasing beyond 16 MiB, and the RAM strap are unexercised.
- Which bank-register values/combinations the stock ever uses, and which flash physical ranges it reads.

### WP1 — Footprint extractor and envelope check

Add an instrumented run mode (it must not change execution or any digest) that outputs, per image/row, as JSON:
- **RAM:** per-address read/write bitmaps for `$0000–$1FFF`, plus *read-before-write* addresses (power-up RAM dependence).
- **Ext RAM:** the same for `$6000–$7FFF`.
- **Registers:** every register address written with the set of values (`$2000–$201F`, `$4100–$410F` and others).
- **Flash reads:** the (bank-register state, CPU address) → physical-address combinations.
- **Flash writes:** every CPU write that reaches flash space (address, value, bank state, FWEN state).
- **Bank-switch latency:** for each bank-register write, how many cycles or instructions pass before the first fetch/read from the remapped window, and whether the executing code itself lies in the window being remapped.

Produce an **envelope** = stock footprint ∪ footprint of cvt runs that reproduce HW-observed-good custom runs (label those `CVT-FOOTPRINT of HW-OBSERVED-GOOD run`). Add `tools/bench/envelope_check.py image row...` that prints excursions with labels. If an envelope tool already exists (see `docs/envelope_review_2026-12-08.md` in the Project, and the `tools/` envelope scripts), extend it rather than duplicating.

**Retro-prediction test (acceptance for WP1).** With zero mechanism assumptions, the envelope check must flag:
- np9's shim-copy rows (every row where the shim was copied; see §4);
- the `d79e78bf`-class loader (saves the slot at `$0F18`, clears `$0F00–$0FFF` for every row);
and must be silent (or minimal) for np9's NROM/MMC3 rows and the stock. Report what it does *not* flag (for example `dd40e286`/`bed3a20c`: all-Alien) — those are not footprint failures, they need Tier 2 or a different cause.

### WP2 — Upper-RAM hypothesis lattice (first Tier 2 target)

**Observation that motivates this (my hypothesis H\*; treat it as a hypothesis, not a fact).**
Every address that `tools/custom_nes/mapper_shim.py` uses is at or above `$0800`: MMC5 `$0800`, VRC `$0A20`, P91 `$0BC0`, MMC2/VRC fallback `$0C00`, CNROM `$0C84`, MMC1 `$0D00`, VRC table `$0EC0`, MMC5 state `$0F10`, VRC shadows `$0F30/$0F31`, MMC2 state `$0F40`, UxROM `$0F60`, aperture `$0FA0`. In np9's hardware matrix, **every row that copied a shim or wrote `$0F00+` state failed and every "shim skipped" row worked**. The later loader saved the slot at `$0F18`, cleared `$0F00–$0FFF`, and sent every row to Alien 3. np9's own T1 RAM probe sampled only `$0000/$0800/$0FFF` against `$1000/$1800/$1FFF`; it did not test `$0F18` directly.

Build a parametric `UpperRamModel` and run at least these variants (all must pass the stock bit-exact, or be eliminated):
- **V0 (current):** 4 KiB distinct RAM, `$1000–$1FFF` mirrors `$0000–$0FFF`.
- **V-nes:** NES-style 2 KiB mirror: `$0800–$1FFF` ≡ `$0000–$07FF`. Then `$0F18 ≡ $0718`, `$0A20 ≡ $0220` (OAM/descriptor area), `$0D00 ≡ $0500`, `$0BC0 ≡ $03C0` (collides with the launch blob at `$0300–$03C6`), and the loader's page-7 clear wipes the slot saved at `$0F18`.
- **V-1k:** 1 KiB mirror (A10 and A11 ignored): `$0Fxx ≡ $03xx`. Then clearing `$0F00–$0FFF` wipes page 3 including `$03FE`.
- **V-open:** `$0800–$0FFF` unreliable or open bus (reads return open-bus data or a bus-held value; writes are lost). Variants: stuck data bit; only some pages real.
- **V-partial:** only the page(s) the stock touches are real RAM.
- Add any further variant the A9 memory map suggests (read the datasheet, do not only take mine).

For each variant × each observation in §4 (and the np9 per-row results), run cvt with the real image and record the predicted row outcome. Output `docs/cvt_memif_hypothesis_matrix_2026-12-xx.md` plus JSON: rows = observations, columns = variants, cells = predicted vs observed. Mark survivors. Also write down, for each variant, what it predicts for flashed image `e6c58c13` (§4 row 11) **before** looking for its result. For orientation, my own prediction table (verify it with the model, do not copy it):
- V-1k predicts `e6c58c13` fails (the `$0F00–$0FFF` clear still runs after the slot copy and hits `$03xx`).
- V-nes and V-open predict it works for NROM/MMC3 rows (slot kept at `$03FE`; page 3 is not cleared), as np9 did.

If several variants survive, design the **single cheapest image/probe row** that separates them, whose result cvt can decode per variant. Previous probes (T1–T5) were never reached in the all-Alien images, so the probe must not depend on the slot flow that is under suspicion (keep `$0207`/`$03FE` handling identical to np9's known-good path). Do not recommend flashing it until the user has asked for it.

### WP3 — Spansion flash device model

Create `cvt/src/spansion_flash.{cpp,hpp}` (or the repo's naming). It sits **behind** the VT18 address-generation stage, so the bus produces a physical flash address (and x8/x16 and BYTE# state), and the flash model returns data or consumes writes.

- **Part and density.** The datasheet covers S29GL128N (16 MiB) up to S29GL512N (64 MiB); the file name says 512N, the shipped image is 16 MiB. `gb_write -y` addressed "sector 115" for a region at physical `$E7E000`: 115 × 128 KiB = `$E60000`, which is consistent with 128 KiB sectors in a 16 MiB part (*unverified: check the programmer source and dump length*). Make density a parameter; default to what the evidence supports; label the choice.
- **States and commands (datasheet p.76 and surrounding tables):** array read (power-up and after RESET#, p.18), unlock cycles (`AA`/`55` at `AAA`/`555` in x8), auto-select (`90`), reset (`F0`), CFI (`98`), program (`A0`), write-to-buffer (`25`/`29`), sector/chip erase (`80`/`30`/`10`), suspend/resume (`B0`/`30`), unlock bypass, status polling (DQ7/DQ6/DQ5/DQ3), power-up write inhibit (p.53). Implement all with unit tests whose expected values you take from the datasheet tables (cite page numbers in the tests).
- **What matters for this project.** The stock performs no flash writes; custom images do execute writes into flash space (mapper shims write to `$8000–$FFFF`). Model what an arbitrary write does when it reaches the flash: valid sequence, partial sequence, or invalid (the datasheet says what the state machine does on an invalid sequence). Then determine, **from the A9 datasheet and the stock**, whether CPU writes to `$8000+` reach the flash WE# at all (FWEN gating, p.27). Label it `UNDETERMINED` unless the stock proves it. np9's MMC3 rows write `$8000+` and worked (*HW-OBSERVED*), so ordinary `$8000+` writes do not break the read path under the default FWEN. Record that as a constraint on the model.
- **Timing.** Read access time (random vs page mode), CPU clock and PPU CHR fetch timing: take numbers only from the datasheets. Default = ideal (no wait states, stock digest unchanged). Add a `timing_risk` report: events where a bank/aperture change is followed by a fetch faster than the datasheet access time. Never invent a wait-state model without a source or an oracle.
- **Acceptance.** Stock 240/240 and digest unchanged with the flash model enabled; unit tests green; `ctest` stays green (25/25 at last count; update the count if you add tests).

### WP4 — Pin-level memory interface and fault injection

Make the path between the VT18 and the flash explicit: `bus → address generation (A9 bank regs, XA/A13–A24, PQ2EN, `$410D` controls) → flash address pins A0..A22 + byte/word → DQ0..DQ15 → data back`. Add a **fault layer** (off by default, never part of the stock capture): stuck-at-0/1 or open (floating = last bus value) on a chosen address/data pin; weak-cell bit flips at chosen addresses.

Purpose: the programmer reads of the np9 re-base `f9df9a76` were inconsistent (`c6615737…` vs `2a143075…`; dumps C and D matched), and the later images (`c0b60679` dead on 12-15 11:35; `d79e78bf`-class: boots, all-Alien, no menu theme) share suspicious symptoms. If the dump files are in the repo, diff them against the intended image; classify the differing bytes by address bits (single-bit stuck, line open, sector-granular, random). Run each fault class on cvt with the real image and see which classes reproduce the observed symptoms (dead boot; boots but wrong row; missing menu theme) **and** which keep the stock digest-equivalent when the fault is absent. Output a table `fault → symptom predicted → matches observation Y/N`, plus a pin checklist for the user. Label it `CONSISTENT-WITH` at best. If dumps are missing, list exactly which dumps/logs you need and stop that sub-task.

### WP5 — Robust pre-flash gate and regression tests

- `tools/bench/preflash_gate.py image`: runs envelope check + all surviving variants + a **power-up RAM fill sweep** (`0x00`, `0xFF`, `0xAA`, `0x55` and ≥3 pseudo-random seeds, for main RAM and ext RAM; the stock must also be 240/240 under these fills, otherwise the stock depends on a specific fill and you must report that finding). Output GO / NO-GO with reasons, each tagged with its evidence label.
- Regression tests (in `ctest`) built from §4 that **must fail** (gate says NO-GO, or cvt reproduces the symptom): np9 shim-copy rows; `d79e78bf`-class image; `dd40e286`; `bed3a20c`. They **must pass**: the stock, np9 NROM/MMC3 rows, and the np3/np6 menu boot. Where a regression is not reproducible, the test is marked `xfail` with the reason, not silently dropped.
- The image's own tables remain a *consistency* check; they must not be reported as launch evidence.

## 4. Calibration corpus (hardware results; verify against `hw_observations.json` and `docs/`)

| # | Image | Observation | Use |
|---|---|---|---|
| 1 | stock `QSS_RetroGamer_stock_rom.bin` (`69981acb…`) | boots and runs all titles | oracle (a) |
| 2 | `custom_16mb.bin`, `hack.bin`, no-`$47` variant (12-08) | dead: no display, no sound | early-boot-chain failures (see `dead_on_silicon_flash_plan`, `np_launch3` docs) |
| 3 | `hack_full_noplayer`, np3, np6 | boot art and menu alive with stock menu music; game launch → black and silent | launch-path failure |
| 4 | np9 `fefcfd0b` (12-12) | NROM + MMC3 rows (shim "skipped") launch their own titles (Alien 3, Batman, Bomberman, SM1, SM3, Bomberman A/B/F/G/C; row D ran Lode Runner). All shim-copied mappers fail: MMC1 (Battle Chess, Bionic, Metroid) black; CNROM (Solar Wars) black; VRC (Contra GS) black; UxROM Castlevania garbled tiles, no sound; Mega Man black; Fairy's Treasure E crashes back to the menu. Probe row decoded T1 pass, T2 fail, T3 fail, T4 pass, T5 pass | key discriminator for H\* |
| 5 | `dd40e286` (menu3 8/8, 12-13) | every row launches Alien 3 | HW-OBSERVED fail |
| 6 | `dfe2ab40` (menu3 9/9, 12-13) | chip unsoldered before any result | **exclude** (no data) |
| 7 | `bed3a20c` (menu3 9/9, 12-14) | verified twice; after a solder repair every row, probes included, launches Alien 3; recordings show three loader beacons on Bomberman and Alien audio on P1/P2 | HW-OBSERVED fail |
| 8 | `f9df9a76` (np9 re-base, 12-14) | first two programmer reads inconsistent; dumps C and D matched; no gameplay result | flash-integrity row (WP4) |
| 9 | `c0b60679` (12-15 11:35) | dead; two dumps matched | dead boot with verified content |
| 10 | `d79e78bf` (*image id unconfirmed, probably*) (12-15 16:10) | boots, every row maps to Alien 3, no menu theme (np3/np6 had it) | HW-OBSERVED fail; slot path via `$0F18`/page-3 clear suspected |
| 11 | `e6c58c13…` diag (release `d85658ac…`; np9 slot flow restored in commit `3f190715`) | flashed with `gb_write -y` (sector 115), verified by two dumps; **gameplay result unknown at the time of writing** | pre-register predictions; check `hw_observations.json` for a newer entry first |

Known facts about the slot path: menu → `$0207` via the descriptor copy at `$E8F4` (8 bytes, byte 7 = slot) → loader at CPU `$E000` (physical `$E7E000`); np9's flow copies `$0207` to `$03FE` before any clear, clears pages 0,1,2,4–7 but **not** page 3, clears `$0F00–$0FFF`, copies the launch blob to `$0300` (ends `$03C6`) and dispatches via `$03FE`; the `d79e78bf`-era loader saved the slot at `$0F18`. The agents' docs attribute the all-Alien regression to the new loader's slot path, mechanism undetermined, and cvt cannot tell np9's flow from it (both pass 37/37). **The memory-interface model must be able to.**

## 5. Things I do not know (do not take them from me)

- Whether `e6c58c13` works on hardware.
- Whether the missing menu theme on row 10 has the same cause as all-Alien.
- Which flash part is fitted (128N vs 512N) and whether any address line above A23 is strapped.
- Whether the programmer's inconsistent reads came from the chip, the clip/solder joint, or the programmer.
- Whether the 256 above-`$07FF` stock addresses are one page.

## 6. Deliverables and order

1. WP0 inventory doc → commit.
2. WP1 footprint tool + retro-prediction results → commit (digest unchanged; show it).
3. WP2 variants + matrix + pre-registered predictions → commit **before** any new hardware result is incorporated.
4. WP3 flash model + tests → commit.
5. WP4 fault layer + table → commit.
6. WP5 gate + regression tests → commit.
After each stage report: stock 240/240 and digest unchanged (paste the numbers), `ctest` count, `check_model_surface.py` result, custom-image outcomes, what remains UNDETERMINED.

## 7. Pre-registration and reporting

- In `docs/cvt_memif_predictions_2026-12-xx.md` write, for each surviving variant, the predicted outcome of each flashed-but-unreported image (at least `e6c58c13`) and commit it before the user reports the hardware result. When the result arrives, add a row to §4 and re-run the matrix; do not edit the old predictions.
- Final summary: three sections only — *Established* (with labels), *Consistent-with but not validated*, *Undetermined (what single observation would settle it)*. No "confirmed"/"validated" for anything fitted to the observations it is compared with.

## 8. Do not

- Add per-title switches or special cases for any custom image.
- Change the stock capture silently.
- Use the image's own tables as launch evidence.
- Edit, flash-write or "fix" images in this task; this task is only the model and the gates. If the model shows an image is bad, say why and what it would take to prove it good, but do not start a new image iteration.
- Claim hardware facts from datasheet text alone.
