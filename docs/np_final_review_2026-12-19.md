# np_final review against the recent docs (2026-12-19)

Image reviewed: `custom_rom/np_final_castlevania.bin`
sha256 `9d158b3672eda24a9ddcb4740481b664c1483edbde038aab0d002e140325bccd`
(26 rows). This is a review of the image and build/tooling against the
`.md` and gate behavior recorded in the repo. No gameplay hardware result is
claimed here that is not in `research/evidence/hw_observations.json`. The
image was flashed successfully and a full Pi readback matched `9d158b36…`
exactly, but no board gameplay observation exists for these bytes. On
2026-12-20 the boot-screen variants `custom_rom/bin/marius.bin` (`bd2db04c…`),
`custom_rom/bin/jens.bin` (`8861a759…`), and `custom_rom/bin/tobi.bin`
(`46fb3129…`, on the replacement Macronix MX29GL128E) were flashed, each with
two independent matching full Pi readbacks; the board currently carries
`tobi.bin`.

## 1. Critical finding fixed earlier: the menu3 base repeated forbidden code

The first `menu3.png` rebuild used `out/build_marius_menu.py` on `np_launch6`
and produced `np_launch6_menu3.bin`. That image **failed**
`launch_contract_gate` at exactly the two menu3 code sites:

- `$07D26E`: got `4c c0 fd da da da 50 99` (`JMP $FDC0`) instead of the
  `np_launch9` icon-blit bytes `99 10 05 ...`
- `$07FDC0`: got code (`95 61 c9 03 e0 07 ...`) instead of `ff ff ff ...`

`np_launch9`, `np_launch6` and the previous image (`49011064`) passed that
gate. The contract gate exists because the menu3 image `bed3a20c` failed all
rows as Alien 3 on hardware. This was a genuine repeat of that mistake.

Fix retained in this image: `custom_rom/np_launch6_menu3art.bin` applies
**only the menu3 art data** (five band atlases, submenu RLE, shared palette
and cursor background tables) on top of `np_launch6`. The menu **code**
remains the `np_launch9`/`np_launch6` bytes. The contract gate passes, and cvt
renders the menu3 background with the normal list and cursor. Never use the
full `np_launch6_menu3.bin`.

## 2. Hardware evidence vs. the row claims

Newest hardware reports in `hw_observations.json`:

- `ce768558a5…` (`np_final_ce768_2026_12_17`): **works:** Mighty Final
  Fight, Super Mario Bros. 3, Nightshade, Solar Wars; **garbled:** Bionic
  Commando (removed), Mega Man (old bytes), Indiana Jones (removed),
  Castlevania; other rows unreported.
- `95197d62…` (`np_launch11`, the last working custom flash image): works:
  Alien 3, Batman, Bomberman (plus controls), SMB1, SMB3, Solar Wars; fails:
  Tetris/Dragon Warrior black, Chip n Dale 2 and Contra GS garbled, all
  eight old CHR-RAM rows; eleven shim titles unreported.

Consequences for the current 26-row image:

- **Mega Man is now a native MMC3 CHR-ROM swap.** The supplied `mmRfix` IPS
  applied to the USA base gives "Mega Man Remastered, MMC3 fix.nes" with
  256 KiB PRG + 256 KiB CHR (catalog id 17, sha256
  `ee56cacab805218f41f3d9fb68160502909ed4d90f85b675ebdd53f0b4dee9bd`).
  `mmRfix` also disables the SRAM/save path (`$A001=$80`), which suits the
  VT18 (no external SRAM). It occupies slot 16: PRG `0x5C0000-0x5FFFFF`, CHR
  `0x800000-0x83FFFF`, `ps=1, group=0xE0, cpu_video=0x24, chr_base=0,
  mirror=0x80`. It has no UxROM shim and no CHR selector. FCEUX title/stage-
  select and level frames are clean (PASS); cvt shows the Cut Man stage
  cleanly. It is **T1** (proven MMC3 mechanism, new ROM). It is on the board
  as part of the 2026-12-20 `marius.bin`/`jens.bin`/`tobi.bin` flashes (full
  readback verified), but no board gameplay observation exists for it yet.
- **Castlevania is still the cvt-only bank-converted implementation**
  (title/gameplay CHR sets selected via `$2018.D6-4`; selector `$07CF`; hook
  CPU `$FDA2`; UxROM shim at ROM `$FF2A`). These bytes were flashed on
  2026-12-20 as part of `marius.bin`/`jens.bin`/`tobi.bin` (full readback
  verified), but no board gameplay observation with them exists yet; the old
  output was garbled. It remains **T2** (with a CHR-bank-convert caveat: only
  two of its four sets are baked, other scenes unverified).
- **Chessmaster is an MMC1 CHR-ROM title**, the class that failed on
  `95197d62` and was never reported on `ce768558`. Its reset-RMW copies are
  all NOPed (9 copies, 0 literal 12-byte patterns in PRG), and its shim is at
  `$0200` (below `$0800`), but it remains unproven (**T2**).
- **Metroid is still a CHR-RAM snapshot** (MMC1→MMC3 mapper hack, no
  CHR-ROM). It is **T3** and snapshot-limited.
- **Mighty Final Fight and SMB3 are no longer T0**: both carry new caves
  (`$FD7C` latch/reload cave for MFF; `$F819→$E262` VSCROL3 cave for SMB3)
  that are not in the `ce768558` bytes. SMB3's split/status bar is fixed in
  cvt, but the new cave bytes are not board-seen; both are **T2**. The rule
  not to modify a T0 title for a cosmetic difference still argues for
  reverting SMB3 to the proven bytes in a future rebase (accepting the cvt
  status-bar offset), or keeping it T2.

## 3. What is clean

- Reachable loader configs: all 26 rows have `$2018` low VRWB bits 0,
  `$03FD=0` (no IVRCH), and snapshot mode. No regular row depends on a
  writable-CHR window.
- Reachable shims: Solar Wars CNROM `$00B0-$0100`, Chessmaster MMC1
  `$0200`, Castlevania selector `$07CF` plus Castlevania UxROM shim in ROM
  `$FF2A`. Mega Man now uses its native MMC3 mapper path (no shim/selector);
  other native MMC3/NROM rows use no shim.
- Dead removed slots 3/10/13/15/17 still carry old ext-SRAM-style shim
  blocks at `$7F00/$7A00/$6200`. They are not reachable from the menu, so
  they are inert, but they are based on the retracted ext-SRAM claim and
  should be repacked out of a future base.
- No reachable program or video window overlaps the template page
  (`$E00000-$E02000`), loader page, menu atlases (`$0A8000`,
  `$0D0000-$0DA000`), boot atlases (`$0F4000-$0F8000`) or menu/boot data.
  Demo domains are packed at `$E02000` (Bad Apple), `$E04000` (HACK.PNG) and
  `$E06000` (FRACTAL).
- `0x068094` is the boot/menu mode byte (data), set to `$E8` by
  `build_marius_boot.apply`; it is not boot-path code.
- Chessmaster: 9 `$EA` runs where the reset RMWs were; 0 literal patterns.
- Reproducibility: `python3 tools/custom_nes/build_megaman_mmc3.py`
  reproduces `remastered_mmc3_usa.nes` byte-identically (`ee56cac…`), and
  `python3 tools/custom_nes/build_np_final.py --castlevania-chr` reproduces
  this image byte-identically (`9d158b36…`, 26 rows).

## 4. Gates on `9d158b36`

- `verify_bin_independent.py`: **PASS** (26 rows).
- `launch_identity_gate.py`: **26/26**.
- `launch_contract_gate.py`: **PASS** (art-only menu3 base).
- `launch_slot_alias_gate.py`: **PASS**, 26/26 full4k and 26/26 mirror2k.
- `ctest --test-dir cvt/build -j 4 --output-on-failure`: **35/35**,
  including `cvt_strict_digest` (stock 240/240, strict digest
  `1d5ee0d12a06573f71ea4f32ef7fc2270588d3923fbaf9c9a8a5383519bb48c3`
  unchanged).
- `preflash_gate.py custom_rom/np_final_castlevania.bin --skip-stock-fills
  --jobs 8 --out-json custom_rom/np_final_castlevania.preflight.json`:
  **GO** (`verdict GO`, `flash_candidate true`, `chr_mode snapshot`).
  - Reasons: **18 GO / 550 RISK**; every RISK is labeled `UNPROVEN` and
    there is no hard NO-GO.
  - Envelope, launch identity and candidate fills: **26/26** under both
    `full4k` and the blocking `mirror2k+G4` profile (14 fill/variant runs all
    26/26).
  - Stock fills were skipped (`stock_fills {}`); stock is verified separately
    by CTest `cvt_strict_digest` above.
  - Hard `FLASH-WRITE` allowlist: per-gid mapper-register address sets with
    FWEN=0 only (`$8000/$8001/$A000/$A001/$C000/$C001/$E000/$E001` subsets
    matching each title's measured footprint). The sole non-mapper item is
    pinned exactly: Ninja Gaiden gid 261 executes its original reset stub
    `INC $FFDA; JMP $C03E` at the end of each 16 KiB bank (original USA ROM
    and MMC3 IPS both contain it), i.e. an ignored ROM-space RMW at `$FFDA`
    with value `$EF` and FWEN=0, not a flash-programming command. Any other
    FLASH-WRITE item fails the gate.
  - Dynamic-CHR images are stamped `COMPARISON IMAGE, NOT A FLASH CANDIDATE`
    and `flash_candidate:false`; `--allow-dynamic-chr` only permits a
    diagnostic run and never makes them candidates.

## 5. Per-row evidence tiers (honest)

| tier | rows | basis |
|---|---|---|
| **T0** (6) | Alien 3, Batman, Bomberman, Solar Wars, Super Mario 1, Nightshade | bytes proven working on `ce768558`/`95197d62` |
| **T1** (14) | Cptn Tubasa, Chip n Dale, Pinball Quest, Excitebike, He-Man, Lode Runner, Ninja Gaiden, Punch Out, Rampage, River City Ransom, Tetris, FRACTAL, HACK.PNG, Mega Man | proven mechanism (native MMC3 or NROM), new title/ROM; no board gameplay observation |
| **T2** (4) | Castlevania, Chessmaster, Mighty Final Fight, Super Mario 3 | unproven mechanism/new cave bytes; cvt-only; no board gameplay observation |
| **T3** (2) | Metroid, Bad Apple | CHR-RAM packed flash snapshot (VRWB=0/IVRCH off); snapshot-limited, not writable-CHR |

`FRACTAL`/`HACK.PNG` are native NROM CHR-ROM/static paths but are new ROMs
(cvt-only). `Castlevania` is T2 with a CHR-bank-convert caveat. No gate run
upgrades a tier; only the six T0 rows have board evidence with these bytes.

## 6. FCEUX / cvt garble sweep (2026-12-19, `9d158b36`)

`cvt_survey` ran all 26 rows at 3600-frame probe (`xresinip=0`): **26/26
menu_ok, no fault**. FCEUX reference frames at 250/500/900/1400/2200/3200/
3500 were compared with `compare_inlevel.py` for the 18 rows with references;
the other 8 were inspected visually in cvt.

- **PASS (7):** Batman 0.0/0.0%, Nightshade 0.0/0.0%, Super Mario 1
  0.0/0.0%, River City Ransom 0.22/0.09%, Rampage 1.44/1.16%, He-Man
  2.80/2.94%, **Mega Man Remastered 1.61/1.67%** (worst frame 2200).
- **WARN, coherent state/timing/palette (9):** Alien 3 9.09/16.39% (worst
  2200; 2px scroll phase), Bomberman 15.42/12.37% (1400; brick/destruction
  state), Castlevania 16.64/22.87% (3200; palette/timing; only title and
  gameplay CHR sets baked, other scenes unverified), Chessmaster
  82.11/56.09% (250; selection/text state), Excitebike 17.95/18.98%
  (1400), Lode Runner 18.27/18.74% (2200; 1px scroll phase), SMB3
  11.91/6.18% (1400; split/status region), Mighty Final Fight 9.65/19.96%
  (900; HUD fixed, state phase), Solar Wars 17.55/12.59% (3500;
  terrain/RNG tilemap state).
- **STATE_DIVERGENCE, coherent titles/dialogue/formation screens (2):**
  Punch Out 119.60/87.12% (900), Cptn Tubasa 70.39/54.54% (3500).
- **NO_REFERENCE, visually coherent in cvt (8):** Pinball Quest, Metroid,
  Tetris, Chip n Dale, Ninja Gaiden, Bad Apple, HACK.PNG, FRACTAL (logo,
  stage, title/menu, level, HUD, snapshot, static viewer, Mandelbrot all
  render coherently at the tested frames).

**Conclusion:** no garble was observed at the tested frames across all 26
rows; the old Mega Man bank-convert garble is resolved by the native MMC3
Remastered swap. This is CVT-MEASURED/FCEUX comparison evidence (plus
visual inspection for the 8 no-reference rows), not hardware proof for the
T1/T2/T3 rows.

## 6b. Preflight changes and current state

- On the earlier `7426d396` image, preflight was NO-GO because the hard
  FLASH-WRITE gate rejected the new native MMC3/CNROM `$8000+` writes from
  swapped ROMs, and Mega Man was still garbled in the sweep.
- Current changes: Mega Man is the native MMC3 Remastered ROM; the gate now
  pins each allowed gid to its exact mapper-register address set with
  FWEN=0, explicitly pins Ninja Gaiden's `$FFDA` reset RMW as the sole
  non-mapper exception, and keeps dynamic-CHR images non-candidates even
  with `--allow-dynamic-chr`.
- The resulting `9d158b36` preflight report is GO as listed in section 4.
- An earlier 2026-12-19 flash attempt failed at the hardware level before
  any sector completed: `gb_write --no-id-check -y` stopped at
  `sector 0 @ 0x000000: erase failed or timed out (sector protected?)`, and
  a read-only `gb_write --id` returned manufacturer/device values
  `0x0031 0x0031 0x0031 0x0031` instead of the S29GL128N
  `0x0001, 0x227E/0x2221/0x2201`; a fresh `gb_dump` likewise read a stuck
  `0x0031` word pattern, and the Pi was safely shut down. After hardware
  repair/power-cycle, `9d158b36` was flashed successfully and a full Pi
  readback matched it exactly.
- On 2026-12-20 after fitting a replacement flash, the first README-style
  write stopped at sector 0 erase. Read-only diagnostics found all Lock
  Register/PPB protection cleared and `WP#/ACC` tied high, but 86 of 128
  volatile DYB bits set (including sector 0). Clearing DYB with the
  datasheet's documented command verified all 128 sectors unprotected
  without changing array contents; the retried `gb_write` completed with 93
  sectors erased and 94 programmed, and two independent full Pi readbacks
  matched `marius.bin` (`bd2db04c…`) exactly.
- The next power-up protection check showed Lock Register `FFFFh`, 0 PPB,
  0 DYB and 0 ASV (no unlock needed), but the pre-write readback was
  `396e636d…` (stock-like minus the first 16 bytes) rather than
  `marius.bin`, consistent with a fresh/replaced flash. `jens.bin` was then
  flashed with 93 sectors erased and 94 programmed, and two independent full
  Pi readbacks matched `8861a759…` exactly.
- The Spansion S29GL128N was then replaced with a pin-compatible Macronix
  MX29GL128E (autoselect ID `0x00C2` / `0x227E 0x2221 0x2201`; Lock Register
  `0xFFFF`, SPB Lock `0x0001` unlocked, 0 SPB/DPB/autoselect-protected
  sectors; no unlock needed). A DQ6 solder fault was reworked and the bit-6
  test passed. The MXIC part has no Unlock Bypass `0x20` command, so a
  temporary MXIC writer using the 32-word write-buffer protocol was used
  without modifying committed utilities. The first full write completed but
  readbacks exposed an A21/GPB7 stuck-high solder bridge (readback sectors
  mirrored target sectors `s | 32`); after removing the bridge, the A21
  toggle check passed, dry-run showed 88 sectors unchanged and 40 to
  program, and the retry completed with 88 unchanged, 40 erased, and 40
  programmed (exit code 0). Two independent full Pi readbacks matched
  `tobi.bin` (`46fb3129…`) exactly. The board now carries `tobi.bin`; no
  board gameplay observation exists for it yet, so T1/T2/T3 rows remain
  unproven on hardware and `tobi.bin` is not hardware-verified.

## 6c. Docs and sidecars synced

- `custom_rom/np_final_castlevania.release.json`: `flash_candidate: true`
  with an explicit successful-flash/full-readback status and unproven-
  gameplay note, current gate results, native Mega Man fields, tier table,
  and flash checklist.
- `custom_rom/bin/{marius,jens,tobi}.{layout,release}.json`: boot-screen
  variants of `9d158b36`, each recording changed bytes (group B only) and
  the same gate battery results; `marius.release.json`, `jens.release.json`,
  and `tobi.release.json` record their 2026-12-20 flashes with two matching
  full readbacks each (`flashed: true`, `hardware_verified: false`);
  `marius`/`jens` note the board was later reflashed with `tobi.bin`, and
  `tobi` records the board currently carries `tobi.bin` on the replacement
  Macronix MX29GL128E. All remain hardware-unverified for gameplay; per-
  variant preflight reports are GO.
- `custom_rom/np_final_castlevania.layout.json` and
  `custom_rom/np_final_castlevania.preflight.json`: match `9d158b36`.
- `custom_rom/bin/{marius,jens,tobi}.preflight.json`: GO (snapshot,
  `flash_candidate: true`) with the same 26-row envelope/identity/fill
  battery under both profiles.
- `docs/np_final_hack_fractal_badapple_domains.md`: updated to this SHA
  (FRACTAL/BAD APPLE/HACK.PNG domains unchanged).
- `docs/np_final_test_sheet.md`: updated to the 26-row order of this image.
- `docs/np_final_recipes_2026-12-17.md`: updated build/gate results, current
  tiers, flash checklist, and dynamic-image non-candidate warning.
- `docs/chr_ram_bank_convert_2026-12-19.md`: marked as historical; current
  Mega Man is the native MMC3 Remastered ROM and the menu has 26 rows.

## 7. Recommendations

1. Keep the art-only menu3 base; never use the full `np_launch6_menu3.bin`
   (it fails the contract gate).
2. Do not advertise T1/T2/T3 rows as hardware-verified. Only the six T0 rows
   have board gameplay evidence with these bytes; do not call `9d158b36`,
   `marius.bin`, `jens.bin`, or `tobi.bin` hardware tested yet.
3. In a future rebase, prefer reverting SMB3 to the proven `95197d62` bytes
   (restores T0; accepts the cvt status-bar offset) and keep MFF T2 unless
   its new cave gets board evidence. Do not modify a proven T0 title for a
   cosmetic fix.
4. The base `custom_rom/np_final_castlevania.bin` was successfully flashed
   and its full Pi readback matched `9d158b36…`; boot-art variants
   `custom_rom/bin/marius.bin`, `custom_rom/bin/jens.bin`, and
   `custom_rom/bin/tobi.bin` were flashed on 2026-12-20 with two matching
   full Pi readbacks each (`bd2db04c…`, `8861a759…`, and `46fb3129…`; `tobi`
   on the replacement Macronix MX29GL128E), so keep `tobi.bin` on the board
   for hardware testing with base `9d158b36` as fallback. `tobi.bin` passes
   the same gate battery and is full-readback verified but remains
   hardware-unverified for gameplay. Before flashing a variant, verify its
   SHA-256 against its own release sidecar and compare a full readback after
   writing. Play T0 rows first followed by T1/T2/T3 rows; record every board
   outcome in `research/evidence/hw_observations.json` with `source=user` and
   the SHA-256 of the on-board image (`46fb3129…` for `tobi.bin`, `8861a759…`
   for `jens.bin`, `bd2db04c…` for `marius.bin`, `9d158b36…` for the base);
   never infer a result. Never flash `custom_rom/np_final_dynamic.bin`,
   `custom_rom/bin/marie.bin`, or any dynamic-CHR image.
5. Repack the inert ext-SRAM-style shim blocks from dead removed slots out
   of a future base.
