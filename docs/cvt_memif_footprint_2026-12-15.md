# CVT memory-interface footprint + envelope (WP1, 2026-12-15)

Scope: WP1 footprint extractor and retro-prediction envelope for the
`vt18-240` model. No new hardware behaviour was introduced; the recorder is
diagnostic-only and off by default.

## Instrumentation

- `MachineBus::set_footprint_enabled(bool)` + `MachineBus::footprint()`
  (`cvt/src/machine_bus.hpp`, `machine_bus.cpp`). Off by default; enabling it
  only observes, never writes machine state.
- `cvt_survey --footprint` writes one `footprint.json` per row alongside
  `meta.txt`.
- Records per image/row:
  - RAM `$0000-$1FFF`: read / write / read-before-write bitmaps.
  - Ext RAM `$6000-$7FFF`: read / write / read-before-write bitmaps.
  - Registers `$2000-$41FF`: read addresses and, for every written address,
    the set of written values.
  - Flash reads: unique `(program bank state, CPU address) -> physical`
    combinations (11-byte bank state: `$4100,$4105,$4106,$4107-$410B,
    $4110,$4111,$411C`), plus unique `(video bank state, PPU address) ->
    physical` combinations (14-byte state: `$4100,$4105,$4106,$2010-$201A`)
    and the 1 KiB physical page bitmap covering every flash read (program,
    vector, video, PCM).
  - Flash-space CPU writes (`$8000-$FFFF`): unique
    `(address, value, bank state, FWEN state)` combinations. FWEN is
    `$410B.D3` (A9 p.27).
  - Bank-switch latency: for every mapping-changing `$4100-$410B` write
    (affected 8 KiB windows changed by the write), cycles/instructions to the
    first read/fetch from an affected window, whether the executing code
    address was in a remapped window, with counts/first site.
- `cvt_board_memory_test` covers the recorder (off-by-default, RAM/ext/register
  bitmaps, flash read/write maps, bank-switch resolution).

## Envelope

Envelope file:
`research/evidence/frozen_model/baseline/memif_envelope.json`
(671 KiB). Built by `tools/bench/build_memif_envelope.py` as the union of:

1. **`IMAGE-PROVEN` oracle stock footprint** — all 240 titles,
   `cvt_survey --probe 3600 --footprint` on `QSS_RetroGamer_stock_rom.bin`
   (`69981acb…`). 240/240 menu ok, 0 faults.
2. **`CVT-FOOTPRINT of HW-OBSERVED-GOOD run`** — the 11 np_launch9 rows that
   worked on silicon (`research/evidence/hw_observations.json`,
   `np_launch9_hardware_matrix`): ALIEN 3, BATMAN, BOMBERMAN, SUPERMARIO 1,
   SUPERMARIO 3, BOMBERMAN A/B/C/D/F/G (records 0,1,4,26,27,29,30,31,32,34,35),
   `cvt_survey --probe 3600 --footprint` on `custom_rom/np_launch9.bin`
   (`fefcfd0b…`).

Envelope contents:

| set | count |
|---|---:|
| RAM read / write / read-before-write | 4059 / 2304 / 2203 |
| Ext RAM read / write / read-before-write | 1211 / 8192 / 45 |
| Register read / written address-value map | 20 / 55 addresses |
| Flash physical 1 KiB pages read | 6406 / 16384 |
| Program bank states seen reading flash | 1805 |
| Video bank states seen reading flash | 2134 |
| Flash-space write tuples (addr,value,bank,FWEN) | 6170 |

Stock-only measurements (all 240 titles, 3600 frames):

- RAM union: 2404 read / 2304 write / 548 read-before-write; above `$07FF`:
  356 read / 256 write (page `$08` writes; matches WP0).
- Ext RAM union: 133 read / 137 write / 43 read-before-write.
- Flash reads cover 6233 distinct 1 KiB physical pages; 1556 program bank
  states; 2046 video bank states; 5346 flash-space write tuples (all with
  `FWEN=0`; stock `$410B` writes never set D3).
- Bank-switch events: 761,018 total, min latency 4 CPU cycles, **0** with
  executing code in the remapped window, 10 unresolved at end of run.
  Registers observed: `$4107` 642,801; `$4108` 117,529; `$410B` 240;
  `$410A` 236; `$4100` 212.

## `tools/bench/envelope_check.py`

Runs `cvt_survey --footprint` for selected manifest rows and prints every
excursion against the envelope with labels (`UNPROVEN` for anything outside
stock ∪ `CVT-FOOTPRINT of HW-OBSERVED-GOOD run`). Excursion classes: RAM /
ext-RAM read/write/read-before-write, register read/write/value, flash
physical 1 KiB page, program/video bank state, flash-space write tuple, and
`BANK-SWITCH-CODE-IN-WINDOW`.

Retro-prediction acceptance (`CVT-MEASURED`):

| image / rows | result |
|---|---|
| stock 240 (all cached 3600-frame footprints compared with the same compare function) | **240/240 INSIDE; 0 excursion rows** |
| stock witness through `envelope_check.py` (8 representative titles incl. BITHA id 124, HASSLE 45, WATER PIPES 107, GRADIRS 41) | **8/8 INSIDE; 0 excursions** |
| np9 HW-observed-good 11 rows (all cached 3600-frame footprints, and live `envelope_check.py` 600-frame run) | **11/11 INSIDE; 0 excursions** |
| np9 shim-copy rows: BATTLE CHESS 242, BIONIC COMMAND 243, CASTLEVANIA 246, CONTRA GS 249, MEGA MAN 256, METROID 258, SOLAR WARS 265 | **7/7 FLAGGED** — every row has RAM writes outside envelope: `$0D00+` (MMC1 rows), `$0F00/$0F60` (UxROM/CNROM), `$0A20-$0F5B` (VRC); plus bank/flash excursions |
| `d79e78bf` row 0 ALIEN 3 | **FLAGGED**: RAM-WRITE `$0F00-$0FFF` (256 addresses; stock read set includes `$0FFC-$0FFF` but no stock write in `$0F00-$0FFF`), RAM-READ `$0F18`, plus a flash-space write difference |

What the footprint envelope does **not** flag: `dd40e286` / `bed3a20c`
(all-Alien menu3 images). Their failure is not an upper-RAM footprint
excursion on the known path; it needs Tier 2 (decode/menu mechanism) or a
different explanation (documented in `docs/np11_slot0_cvt_regression_2026-12-14.md`).
The envelope also does not claim that an INSIDE row is correct: it only says
the accesses are within the proven + HW-observed-good footprint.

## Regression / digest status

- `cvt_strict_digest` (stock 240, strict oracle, capture digest):
  **PASS**, 110.0 s, digest `1d5ee0d12a06573f71ea4f32ef7fc2270588d3923fbaf9c9a8a5383519bb48c3`
  (240/240 launch, 0 faults, 0 flags).
- `cvt_board_memory_test`: PASS (including footprint recorder unit test).
- `check_model_surface.py`: pre-existing 12 findings (5 diagnostic env names
  `CVT_LAUNCH_LOG`, `CVT_PC_LOG`, `CVT_PC_DUMP`, `CVT_PC_FROM`, `CVT_PC_TO`
  plus `CVT_ROW_SETTLE`, `CVT_START_HOLD`; existing unused `set_profile`; old
  `--ppu-read-open-bus`/`--cpu-skew-percent` gate flags). WP1 did not add any
  new model selector; `--footprint` is an observation-only switch.


## Addendum 2026-12-16: low-RAM image footprint

The 2026-12-16 candidate (`custom_rom/np_launch11.bin`, SHA-256
`002a4a07cbd4aa4951c7ea75844181419db13544fceaed63392b174ce0728203`)
places all library-row shim/state segments below `$0800` and moves the loader
dispatch vector to `$03EA/$03EB`. Its 29-row default 3600-frame footprint is
recorded in `research/evidence/memif_low_ram_footprint_2026-12-16.json`.
Loader/shim/state introduce zero RAM writes above `$07FF` on library rows;
the remaining high-RAM footprint entries are pre-existing stock game-payload
accesses (Captain Tsubasa reads, Castlevania `$0800` write, Mega Man `$0F0F+`
reads, SMB3 `$18FE+` reads). The P2 probe row alone retains the deliberate
high-RAM legacy template and probe writes. See
`docs/cvt_memif_low_ram_layout_2026-12-16.md`.
