# Addendum 3 results, diagnostics fixes, audits and release candidate (2026-12-16)

Follows Addendum 3 (`docs/cvt_memif_addendum3_after_95197d62_2026-12-16.md`).
Evidence labels remain **HW-OBSERVED**, **IMAGE-PROVEN**, **CVT-MEASURED**,
**A9-PRINTED**, **INFERENCE**, **UNKNOWN**; no model was fitted to a result
and the Addendum 2 pre-registration in
`docs/cvt_memif_predictions_2026-12-16.md` is preserved unedited.

## 1. What the `95197d62` run settles (and what it does not)

The flashed image was `custom_rom/np_launch11.bin`, SHA-256
`95197d62ec444fde97986d7b86da4939cf6bc1c493ae84192e16517c4404d166`.
The audio result comes from FFT fundamental extraction of count-coded beeps
(`research/np_launch11/Boad probe m.m4a`, `Board probe s-1.m4a`), not
loudness.

| Item | Status now | Basis |
|---|---|---|
| Launch failures (all-Alien) were RAM-side, not data-side | **Settled (HW-OBSERVED + inference)** | With slot/params/blobs/loader below `$0800`, the NROM/MMC3 rows, all Bomberman controls and Solar Wars (CNROM) launch their own titles; only RAM placement changed. |
| `$0800-$0FFF` is not usable as independent launch RAM | **Settled for engineering (HW-OBSERVED)**; mechanism is INFERENCE | `d79e78bf` and `1dd2cd8b` lost upper-RAM slot/state; 95197d62 P1 T1 **FAIL** and P1 T1b **FAIL**. |
| Context-dependent decode (`context-mirror2k`) | **FALSIFIED** | Pre-registered prediction was P1 T1b/B5 PASS; hardware gave **FAIL**. |
| Static `mirror2k` vs unreliable upper RAM | **Open; no longer worth a flash** | B3's page map was uninformative (beep-order defect). Engineering keeps all launch state below `$0800` (or in hardware-real ext SRAM for shims). |
| np9 "T1 PASS" | **Downgraded to DECODE UNRELIABLE** | Volume-coded RMS decode on a shared-period probe; phone/AAC distorts amplitude/harmonics. The count-coded FFT 95197d62 T1 FAIL is the better measurement. |
| Flash read integrity at console speed | **Good for paths tested (HW-OBSERVED)** | 95197d62 P1 T3 **PASS**, T4 **PASS** (np9 v1 T3 FAIL was decode-unreliable). T5 FAIL is not informative until first failing case index is reported. |
| Ext. SRAM `$6000-$7FFF` | **Real writable 8 KiB RAM (HW-OBSERVED)** | 95197d62 T2 **class 4 / size 8K**; np9 previously executed probe code from `$6100`. |
| P1 T5 FAIL | **Not informative yet** | Old probe reports only pass/fail; cvt also fails the same case 8. Fixed probe reports the first failing case index. |
| CHR-RAM T6a/T6b FAIL | **Lead, not a settled root cause** | Both tests are unvalidated cvt model assumptions and neither is an upper-RAM test; see §3.1. |
| MMC1/VRC hardware failures while cvt passes | **Open** | Not RAM alias; ranked unmodelled shim/mapper paths are in §3.3; no cause claimed without a test. |

P1 results on 95197d62: T1 FAIL, T2 class 4 real writable RAM / 8K, T1b
FAIL, T6a FAIL, T6b FAIL, T3 PASS, T4 PASS, T5 FAIL, alive/finished OK.
First-failing indices were not available in that build; the fixed
`np_launch12` reports them.

Loader beeps on 95197d62: stage beacons and the first B3 baseline tone were
audible; **B1/B2/B4 and the B3 page slots were silent** because `b_play` and
`ext_tone` wrote `$4003` before enabling `$4015`.  P2 audio was unreliable/
looping because B3 sentinels at `$08CE-$0FCE` overwrote the obsolete high-RAM
P2 template (`$0ACE`, `$0CCE`, `$0DCE`, `$0ECE`); P2 is invalid for this
image.

Game results (HW-OBSERVED visual/gameplay):

- Working: ALIEN 3, BATMAN, BOMBERMAN, SUPER MARIO 1, SUPER MARIO 3
  (NROM/MMC3); BOMBERMAN A NP6, B HARD, C STOCKREG, F STOCKSHAPE, G PREAMBLE;
  SOLAR WARS (CNROM).
- Failing: TETRIS / DRAGON WARRIOR black (MMC1 CHR-ROM); CHIP 'N DALE 2
  garbled (MMC1); CONTRA GS garbled (VRC2b); all eight EXP CHR-RAM titles
  (BATTLE CHESS, BIONIC COMMANDO, CASTLEVANIA, INDIANA JONES, MANIAC MANSION,
  MEGA MAN, METAL GEAR, METROID) garbled/black; FAIRY'S TREASURE E
  blip/flash/black.
- Not reported this run (UNTESTED, not inferred): CAPTAIN TSUBASA II,
  CHESSMASTER, EXCITEBIKE, HE-MAN, LODE RUNNER, MIGHTY FINAL FIGHT,
  NIGHTSHADE, NINJA GAIDEN, PUNCH OUT, RAMPAGE, RIVER CITY RANSOM.

### Reporting summary: Established / Consistent-with / Undetermined

**Established (HW-OBSERVED/CVT-MEASURED as labeled):** `$0800-$0FFF`
is not usable as independent RAM on this board (95197d62 P1 T1/T1b FAIL),
`context-mirror2k` is falsified, T2 shows 8K real writable ext SRAM, T3/T4
PASS and T5 FAIL (first-failing index unavailable in the old probe), static
`mirror2k` is the conservative pre-flash gate model (INFERENCE, not proven),
np9 T1/T2/T3 are decode-unreliable volume/RMS results, NROM/MMC3/CNROM
proven rows and Bomberman controls work on 95197d62, and the fixed
diagnostics build/gates pass offline.

**Consistent-with (not proof):** the all-Alien failures are RAM-side rather
than data-side (the payload/menu bytes are the same and only RAM placement
changed for the working rows); CHR-RAM partial tiles could be either
mis-mapped runtime uploads or the packed static CHR snapshots showing
through the flash path; MMC1/VRC divergence is in unmodelled legacy-write/
register-timing/shim-translation paths, not RAM alias; ext-SRAM shim
relocations fit the observed free ext pages.

**Undetermined:** the board's exact CHR-RAM/VRWB and internal-IVRCH mapping
(T6a/T6b FAIL against unvalidated cvt assumptions; corrected probe required),
the root cause of Tetris/Dragon Warrior/Chip 'n Dale 2/Contra GS hardware
failures, whether any CHR window exists under other register/bank settings,
and the timing/side-effect semantics of legacy mapper writes on silicon.
Bionic Commando and Metroid shim low-RAM proofs also remain failed/UNPROVEN.

## 2. Diagnostics fixes and implementation

### 2.1 Beep order (HW-OBSERVED defect, fixed)

`tools/custom_nes/loader_v2.py`: `b_play` and `ext_tone` now enable `$4015`
before writing `$4000` and the final `$4003`, so hardware triggers every tone.
`ext_tone` is also **count-coded** now: every B3 page/region and B4 region
emits 1 tone for pass or 2 tones for fail at constant `$4000=$BF`, with no
loudness/volume distinction.  The same ordering is asserted for the probe
`beep` routine in `tests/test_custom_loader_table.py`, wired as CTest
`cvt_custom_loader_table`.
The B1/B2 routines were also moved from `$FF00` to `$FF20` because the P1/P2
probe blobs grew through `$1F18`; the builder now asserts
`PROBE_SRC + total <= BEACON_EXT_ADDR` so probe blobs can never overwrite the
tone routines (this overlap was also present in 95197d62 and contributed to
silent B1/B2).

### 2.2 P2 retargeted to low shims + build-time disjointness

`low_shims.p2_shim_bundle()` places the P2 UxROM/CNROM/MMC1/VRC test shims
in `$0400-$05F1`, above the P2 probe code (ends `$03CE`) and below `$07FF`.
The builder asserts that diagnostic templates never touch:

- B3 writes: `$03FC` and `$08CE-$0FCE`;
- T1b writes/restores: `$00CE-$07CE` (leaving `$07CE` as its code gap);
- loader launch/parameters `$0300-$03FF`;
- P2 probe code, or each other's footprint.

`verify_bin_independent.py` independently rechecks the same exclusions.
P2's template no longer uses any upper RAM.

### 2.3 T1 / T5 first-failing indices

- **T1** now reports a count-coded code instead of pass/fail: `1 = PASS`;
  `N >= 2` means first failing check = `N - 1` (1-based) in this fixed order:
  1. `$0000` readback, 2. `$0800` readback, 3. `$0FFF` readback,
  4. `$1000` aliases `$0000`, 5. `$1400` aliases `$0000`,
  6. `$1800` aliases `$0800`, 7. `$1C00` aliases `$0FFF`,
  8. `$1FFF` aliases `$0FFF`.
  Mapping is written to `np_launch12.probe.json.result_codes.t1_first_fail`.
- **T5** reports `1 = PASS`; `N >= 2` means first failing case index =
  `N - 1` (1-based). The probe shape order is in
  `probe_shapes.t5_included`/`t5_excluded` in the probe JSON. Simulation:
  cvt's known case 8 failure decodes as code 9.
- T1b (B5) remains marker + short count (`1 = PASS`, `2 = FAIL`) after the T2
  register plate.

### 2.4 New fixed candidates

- Diagnostic (beacons): `custom_rom/np_launch12.bin`, SHA-256
  `9b43e3d554db485d2211cc98cdf591322d754623734e7ddfd1d530169085ba8b`
  (built, not flashed). Metadata sidecar `custom_rom/np_launch12.probe.json`
  and layout sidecar `custom_rom/np_launch12.layout.json`; the shared
  `research/evidence/memif_low_ram_layout_2026-12-16.json` now describes this
  candidate.  Its offline preflight
  (`preflash_gate.py --skip-stock-fills --probe 600`, full4k + mirror2k) is
  **GO** (`research/evidence/memif_addendum3_np12_preflight_2026-12-16.json`).
- Release candidate (no beacons): `custom_rom/np_release_proven.bin`,
  SHA-256 `e5e5280effb257a265ccb6990117d02f2e7f66adc33ee31edf140bb2b01699a2`;
  see §4.

## 3. Audits

### 3.1 CHR-RAM T6a/T6b audit (INFERENCE; lead not settled)

Detailed code audit: `docs/cvt_memif_chr_ram_t6_audit_2026-12-16.md`.

- Both tests execute in the probe below `$0800` and use only CPU registers
  (`$2006/$2007/$2010/$2018/$4105`) and PPU addresses.  **Neither test uses a
  CPU address >= `$0800`**, so their failures are not caused by the
  `$0800-$0FFF` alias and say nothing about upper RAM.
- T6a sets `$2018=1` (VRWB), `$2010=0`, leaves `$4105=0` from the loader, and
  writes/readbacks PPU `$0000/$1000/$1FFF` via `$2006/$2007`.  cvt's
  `external_chr_ram_enabled()` treats any nonzero `$2018.D2:D0` in Type 1 as
  an 8 KiB writable cartridge CHR window.  A9 p.41 calls VRWB "Video bank
  when accessing video data"; A9 only documents internal 2 KiB VRAM and
  external video memory, and stock never writes a nonzero VRWB.  This cvt
  rule is an **unvalidated INFERENCE**, not proven by A9 or the stock oracle.
  In 95197d62 T6a ran after T2 had set `$4100=$70` (low nibble 0); no path
  proved that this selects the external 8 KiB SRAM behind `X67CSB`
  (A9 p.4/p.8).  Hardware FAIL falsifies the cvt model as exercised, not
  "no CHR window exists".
- T6b sets `$2018=0`, `$4105=$20` (IVRCH), and writes/readbacks PPU
  `$0000/$0400` through `$2006/$2007` (XRC=0, the external video path per A9
  p.8 Table A1).  cvt redirects XRC=0 CPU `$2007` accesses to the shared
  2 KiB internal VRAM whenever `$4105.D5=1`.  A9 p.26 says IVRCH enables
  internal VRAM as "vector and character RAM both", but does not state that
  `$2007` with XRC=0 writes/readbacks are redirected; stock never sets
  `$4105.D5` (stock writes `$4105` only 0-7).  Hardware FAIL means the cvt
  readback path is not how this board behaves (or requires additional
  register/address conditions); it is a lead, not proof the internal CHR path
  is absent.
- Partial correct tiles in Mega Man/Bionic do show some CHR data is fetched,
  but the image also packs CHR snapshots into the CHR-RAM titles' video flash
  windows, so correct tiles alone do not prove runtime `$2007` uploads land.
  A follow-up probe should test (a) readback interlocks, (b) writes with
  XRC=1/nametable addresses, (c) VRWB/bank bits with `$4100`/`$2018`
  combinations and (d) a rendered pattern check before/after upload.  Until
  then the external-SRAM-as-CHR and IVRCH mappings are **INFERENCE**.

### 3.2 Shim placement: low RAM vs external SRAM

New layout/proof details:
`docs/cvt_memif_low_ram_layout_addendum3_2026-12-16.md`; machine-readable:
`research/evidence/memif_ext_sram_audit_2026-12-16.json`,
`research/evidence/memif_low_ram_store_scan_2026-12-16.json`,
`research/evidence/memif_low_ram_proof_2026-12-16.json`.

- The stack page `$0100-$01FF` is no longer used for shim code **or state**
  in any library row (asserted by the unit test and independent verifier).
- Slots 2 (Battle Chess), 8 (Chip 'n Dale 2, state only), 9 (Contra GS),
  10 (Dragon Warrior), 13 (Indiana Jones), 15 (Maniac Mansion), 16 (Mega
  Man), 17 (Metal Gear) and 25 (Solar Wars) are placed in per-title free
  external SRAM pages (`$6200`, `$7A00`, `$7F00`) from the 3600-frame
  `--ext-ram-watch --footprint` survey.  External SRAM is HW-OBSERVED real
  8 KiB RAM and code execution from it was HW-OBSERVED in np9; the specific
  shim relocations are **CVT-MEASURED/INFERENCE**, not individually
  hardware-proven.
- Slots 3 (Bionic Commando), 6 (Castlevania), 7 (Chessmaster), 18 (Metroid)
  and 28 (Tetris) stay in non-stack low RAM.  Per-title game usage and
  placement risk are recorded in the ext audit JSON; Bionic and Metroid
  write the full 8 KiB ext range, so ext SRAM is not free for them.
- Stronger proof for low-RAM titles (12000-frame deterministic randomized
  controller script, both full4k and mirror2k, plus cvt game-PC `--low-watch`
  and a raw linear store scan):
  - **PASS:** Castlevania, Chessmaster, Tetris (`0` faults, `0` low-watch
    violations in 12000 frames).
  - **FAIL / BLOCKED:** Bionic Commando and Metroid still receive game-PC
    writes into protected bytes during randomized play (Bionic faults at
    frame 2249; Metroid faults at frame 2787/5151 with 8 low-watch violations from game-code writes at `$F64E/$F65C`).  Their shim
    work is **UNPROVEN** and must not be flashed as a fix until relocated or
    further clear/data paths are resolved.
- Clear-loop patches actually required:
  - **Bionic Commando** depends on two patches: the original clear-end
    page 7→5 patch and a second clear routine (`$DFC4`) redirected to a ROM
    stub that skips `$06BA-$0753`.
  - **Metroid** starts its reset low-RAM clear at page 3 instead of 7 (pages
    4-7 are loader-cleared before template copy; the shim occupies pages
    4/6).
  - The patches formerly applied to slots that are now in ext SRAM were
    removed so those games clear normally.

### 3.3 MMC1/VRC hardware failure: ranked unmodelled paths

No cause is claimed; each item needs a discriminating hardware test.

1. **Legacy `$8000+` write decode when FWEN=0** (highest rank).  cvt maps
   writes to `$4105`, `$2012-$2017`, `$4107/$4108`, `$4106` using an
   MMC3-shaped map inferred from the stock image, not printed by A9 p.27.
   Stock 240 exercises `$8000+` writes and proves only that they do not
   corrupt the flash read path; MMC1/VRC shims rely on legacy writes through
   the aperture helper and MMC1/VRC code paths, while NROM/MMC3 and Solar
   Wars (CNROM) work with their own aperture pattern.  Hardware side effects
   of the legacy decoder (address/data latency, ignored writes, selector
   granularity) are **UNDETERMINED**.
2. **Register side effects/timing of `$4107-$410A`/`$410B`** during a shim
   call.  cvt updates bank registers immediately and only counts timing-risk
   events above tACC; real hardware may latch differently across a multi-store
   MMC1 serial collapse or VRC burst, especially if code executes from a
   remapped window (`$410B.D3`/PS2/PQ2EN combinations).  Stock exercises the
   registers at launch and in games, but not these shim write sequences.
3. **MMC1 mode interpretation in the compact shim** (`apply_prg`/`apply_chr`
   collapse modes 0/1/2/3 to 16 KiB mapping; 4 KiB vs 8 KiB CHR mode is
   inferred from `$4105` K/bit), plus `$8000` RMW/reset semantics.  Stock
   exercises MMC1 modes separately; the shim's collapse is not stock-proven.
4. **VRC2b composite-set table / nibble-burst ordering and `$4105` COMR7
   toggling.**  cvt accepts the 12-set hash table and immediate window
   rewrite; hardware timing of repeated `$2012-$2017`/`$4105` bursts near
   raster edges is not modelled.  Stock exercises VRC through its own
   mapper path?  Stock 240 has no VRC2b title (custom only), so this path is
   outside the oracle.
5. **CHR-RAM / video write path interaction** for CHR-RAM MMC1/UxROM titles
   (T6a/T6b unvalidated).  This confounds Battle Chess, Bionic, Castlevania,
   Mega Man, Metroid, Maniac Mansion, Indiana Jones, Metal Gear; it does not
   explain CHR-ROM Tetris/Dragon Warrior/Chip 'n Dale 2/Contra GS, which
   remain the clean MMC1/VRC shim tests.
6. **ROM/CHR packing overlaps** (e.g. CHR-RAM video windows can overlap the
   loader template physical page `$E00000` used by Battle Chess's video
   block 7) are an image-side hazard to audit separately; stock does not
   exercise them.

## 4. Release candidate

`custom_rom/np_release_proven.bin` (no beacons), SHA-256
`e5e5280effb257a265ccb6990117d02f2e7f66adc33ee31edf140bb2b01699a2`.
It contains **6 menu rows only** (custom boot/menu + hardware-proven rows);
all unproven library and all diagnostic rows are removed from the menu
(`LIST_COUNT=6`, records 6-39 inactive `$AA`).  Machine-readable sidecars:
`custom_rom/np_release_proven.release.json`,
`custom_rom/np_release_proven.layout.json`,
`research/evidence/memif_release_proven_preflight_2026-12-16.json`.

| Row | Title | Mapper/path | Evidence |
|---:|---|---|---|
| 0 | ALIEN 3 | MMC3, no shim | HW-OBSERVED working on 95197d62 (and np9) |
| 1 | BATMAN | MMC3, no shim | HW-OBSERVED working on 95197d62 (and np9) |
| 2 | BOMBERMAN | NROM, no shim | HW-OBSERVED working on 95197d62 (and np9) |
| 3 | SOLAR WARS | CNROM, shim | Title/mapper HW-OBSERVED working on 95197d62 with low shim; release relocates that 81-byte CNROM shim to ext SRAM `$6200` (CVT-MEASURED only; new placement untested) |
| 4 | SUPER MARIO 1 | NROM, no shim | HW-OBSERVED working on 95197d62 (and np9) |
| 5 | SUPER MARIO 3 | MMC3, no shim | HW-OBSERVED working on 95197d62 (and np9) |

Custom boot and GAME SELECT are HW-OBSERVED alive; no probe rows, no
beacons, no diagnostic writes are exposed.  Unproven payloads physically
remain in the inherited base image's inert blocks (not reachable from the
menu) and are not advertised as release rows.

Gates run on this exact image (CVT-MEASURED):

- `verify_bin_independent.py`: PASS, 6 rows, sha `e5e5280e…`.
- `launch_identity_gate.py`: 6/6 full4k and 6/6 `--ram-decode mirror2k`.
- `launch_contract_gate.py`: PASS (np9 menu bytes/contract preserved).
- `launch_slot_alias_gate.py --no-legacy`: full4k 6/6, mirror2k 6/6 PASS.
- 6-title survey 1200 frames: 6/6 `menu_ok`, 0 faults.
- `preflash_gate.py --probe 1200 --jobs 8` (full gate; envelope, launch
  identity and seven RAM fills under **both full4k and mirror2k**, plus the
  stock 240 fill sweep under mirror2k): **GO**; every stock fill is 240/240
  menu/no-fault (`research/evidence/memif_release_proven_preflight_2026-12-16.json`).
  Expected `UNPROVEN` envelope risk labels remain for title-specific
  register/audio/flash traces and Solar Wars ext-RAM reads at `$6200`.
  Stock 240 under `--ram-decode mirror2k` with the full six-capture 3600-frame
  strict survey was also rerun: 240/240, 0 faults, 0 moved titles, digest
  `1d5ee0d12a06573f71ea4f32ef7fc2270588d3923fbaf9c9a8a5383519bb48c3`
  (matches `CURRENT_DIGEST`; evidence
  `research/evidence/memif_stock_mirror2k_digest_2026-12-16.json`).
- Known risk: Solar Wars's ext-SRAM placement and the other ext/low shim
  relocations have not themselves been hardware-tested; only the original
  row implementations were.

## 5. Hardware observation report with decode method

Source of truth: `research/evidence/hw_observations.json` (includes
`decode_method_table` and the structured `addendum3_2026_12_16` block).
Decode methods: **volume-coded RMS** is unreliable; **count-coded FFT** is the
only accepted probe method.

| Image/observation | Date | Result (label) | Probe-audio decode method |
|---|---|---|---|
| `QSS_RetroGamer_stock_rom.bin` `69981acb…` | 2026-12-05 | ALIVE, the only hardware-proven oracle (IMAGE-PROVEN) | n/a (visual/gameplay) |
| `custom_16mb.bin` `9e3bb6e7…` | 2026-12-08 | DEAD (IMAGE-PROVEN) | n/a |
| `hack.bin` `34cd1bfd…` | 2026-12-08 | DEAD (IMAGE-PROVEN) | n/a |
| `hack.bin` without `$47` write | 2026-12-08 | DEAD (IMAGE-PROVEN) | n/a |
| `hack_full_noplayer.bin` `cd42d719…` | 2026-12-09 | PARTIAL: menu alive; Alien 3 black (IMAGE-PROVEN) | n/a |
| `np_launch3.bin` `151ee007…` | 2026-12-10 | PARTIAL: menu alive; Alien 3 black (IMAGE-PROVEN) | n/a |
| `np_launch4.bin` `9e8e9ea6…` | — | UNTESTED | n/a |
| `np_launch6.bin` `d1894e04…` | 2026-12-11 | PARTIAL: menu alive; Alien 3/Bomberman black (IMAGE-PROVEN) | n/a |
| `np_launch8.bin` `b5a18409…` | — | UNTESTED (data bug: Lode Runner) | n/a |
| `np_launch9.bin` `fefcfd0b…` | 2026-12-12 | matrix: NROM/MMC3/Bomberman work; shim rows fail; probe T1 pass/T2 fail/T3 fail/T4 pass/T5 pass | **volume-coded RMS, v1 shared-period probe — DECODE UNRELIABLE; T1/T2/T3 withdrawn** |
| `np_launch10.bin` `00efb923…` | — | UNTESTED | n/a |
| `np_launch11.bin` `dd40e286…` | 2026-12-13 | FAIL menu launch identity: all rows Alien 3 (HW-OBSERVED) | n/a |
| `np_launch11.bin` `dfe2ab40…` | 2026-12-13 | FLASHED only; no gameplay result (HW-OBSERVED flash) | n/a |
| `np_launch11.bin` `f9df9a76…` | 2026-12-14 | FLASHED/readback verified; no gameplay result | n/a |
| `np_launch11.bin` `bed3a20c…` | 2026-12-14 | FAIL all rows Alien 3; probe beeps undetermined | no usable probe decode (UNDETERMINED) |
| `np_launch11.bin` `d79e78bf…` | 2026-12-15 | FAIL all rows Alien 3; sound works | n/a |
| `np_launch11.bin` `1dd2cd8b…` | 2026-12-15 | FAIL all rows Alien 3; sound works | n/a |
| `np_launch11.bin` `7ef60b17…` | 2026-12-15 | UNTESTED | n/a |
| `np_launch11.bin` `95197d62…` | 2026-12-16 | P1 T1 FAIL, T2 class4 8K, T1b FAIL, T6a FAIL, T6b FAIL, T3 PASS, T4 PASS, T5 FAIL; games as §1; P2 invalid; B1/B2/B4/B3 pages silent | **count-coded FFT fundamental extraction** (P1 reliable; P2 invalid; B1/B2/B4/B3 pages uninformative due beep-order defect) |

`np_launch12.bin` (`9b43e3d5…`) and `np_release_proven.bin` (`e5e5280e…`)
are **UNTESTED / not flashed**.

## 6. Next flash prerequisites

1. If a new diagnostic flash is requested, the pre-registration for
   `np_launch12` is `docs/cvt_memif_predictions_addendum3_2026-12-16.md`;
   keep it committed before any flash.
2. Re-run the full pre-flash gate including stock fills under mirror2k before
   flashing either candidate.
3. Do not flash until requested; rollback remains `np_launch9.bin`
   (`fefcfd0b…`).
