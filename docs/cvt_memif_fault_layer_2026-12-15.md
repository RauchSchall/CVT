# CVT pin-level flash interface and fault layer (WP4, 2026-12-15)

Scope: explicit VT18→flash pin path and opt-in fault injection. Off by
default; absent faults leave the stock model/digest untouched.

## Explicit path and fault layer

`ProgramMemory`/`MachineBus` address generation produces a physical byte
address; `SpansionFlash` applies the pin-level model explicitly:

```
bus address generation (A9 banks/aperture)
  -> physical flash address
  -> A22:A0 address-pin faults (stuck-0, stuck-1, open = last pin value)
  -> array cell (including sparse programmed/erased overlays)
  -> weak-cell XOR mask at chosen byte addresses
  -> DQ15:DQ0 data-pin faults (stuck-0, stuck-1, open = last data-bus value)
  -> CPU read data
```

Implementation: `SpansionFlash::PinFaults` and `set_pin_faults()`,
`add_weak_cell_flip()`, `clear_pin_faults()`,
`clear_weak_cell_flips()` in `cvt/src/flash_device.hpp`. Address faults are
applied on reads and writes; data faults are applied on array reads/writes.
The latches are reset by `set_pin_faults`/`clear_pin_faults`; no faults are
active by default (`pin_faults_active()==false`).

`cvt_survey` exposes opt-in diagnostic flags (never used by the oracle/gate
default path):

- `--flash-addr-stuck-low MASK`, `--flash-addr-stuck-high MASK`,
  `--flash-addr-open MASK` (A22:A0 bits)
- `--flash-data-stuck-low MASK`, `--flash-data-stuck-high MASK`,
  `--flash-data-open MASK` (DQ15:DQ0 bits)
- `--flash-weak-flip ADDR:MASK` (repeatable; byte address XOR mask)

When any flash fault is supplied the survey re-runs `Machine::reset()` after
installing it so reset-vector faults are visible; with no fault flags the
reset sequence and stock path are unchanged.

Unit tests (`cvt_flash_device_test::test_pin_faults_and_weak_cells`):
data stuck-0/stuck-1, data open holding last-bus value, address open holding
last-address value, and weak-cell XOR flip; clearing restores exact array
data. Other fault-path tests (`test_flash_fwen_writes_and_timing_risk`)
confirm FWEN=0 does not write the flash and FWEN=1 does, and that default
100 ns timing has 0 risk events.

## Symptom-class matrix (CONSISTENT-WITH at best)

Tool: `tools/bench/flash_fault_matrix.py`; JSON:
`research/evidence/flash_fault_matrix_2026-12-15.json`. It runs the current
`np_launch11` image on 3 rows (`ALIEN 3` slot 0, `BOMBERMAN` slot 4,
`CONTRA GS` slot 9), 600 frames, and classifies menu/launch state.

| fault class (diagnostic injection) | predicted symptom | c0b60679 dead `Y/N/UNDET` | d79 wrong row/no theme `Y/N/UNDET` |
|---|---|---|---|
| none (control) | no visible fault (3/3 ok) | — | — |
| A0 stuck0 / open | mixed dead/wrong row | symptom-class Y (dead component) | UNDET (not all-row slot0) |
| A0 stuck1 | mixed dead/wrong row | Y (symptom-class) | UNDET |
| A12 stuck0 / open | dead boot (all rows) | Y (symptom-class) | N (no launch) |
| A12 stuck1 | mixed dead/wrong row | Y (symptom-class) | UNDET |
| A20 stuck0 / open | boots, all rows wrong row | N (c0 dead) | symptom-class Y (wrong row) |
| A20 stuck1 | dead boot | Y (symptom-class) | N |
| DQ0 stuck0 / stuck1 / open | dead boot | Y (symptom-class) | N |
| DQ7 stuck1 | dead boot | Y (symptom-class) | N |
| DQ7 stuck0 / open | mixed dead/wrong row | Y (symptom-class) | UNDET |
| weak flip reset-vector low bit0 | no visible fault | N | N |
| weak flip reset-vector low bit7 | dead boot | Y (symptom-class) | N |
| weak flip reset-vector high bit7 | dead boot | Y (symptom-class) | N |
| weak flip slot descriptor bit3/bit0 | boots, only CONTRA GS wrong row | N (c0 dead) | symptom-class Y (wrong row, single-row not all-row) |

Evidence labels: `CVT-MEASURED` for matrix cells, `CONSISTENT-WITH` for any
symptom match; never "confirmed". **These are symptom-class matches only, not
identification of the board fault**: the actual programmer dump files are not
in the repository, so the real fault class is `UNDETERMINED`.

Observed symptom notes:

- **c0b60679** (dead boot; two matching programmer dumps per
  `hw_observations.json`): many pin-stuck/open faults produce a dead boot;
  this is consistent with a dead-boot symptom but cannot identify which
  line, if any, is faulty.
- **d79e78bf** (boots, every row Alien 3, no menu theme): A20 stuck0/open
  and descriptor weak flips produce wrong-row launches; the actual d79
  all-row Alien symptom is already reproduced by Tier-2 `page0f-alias07`
  under CVT for this image, with no need for a flash fault. The **missing
  menu theme** is not classified by this script: there is no menu-theme
  audio oracle in `cvt_survey` to distinguish it from the wrong-row state;
  that symptom remains `UNDETERMINED` here.
- **f9df9a76** inconsistent programmer reads (`c6615737…` vs `2a143075…`;
  C/D matched source): **cannot run the dump-diff/fault-class subtask**
  because raw dump files are absent. Needed files/logs:
  1. all raw 16 MiB binary dumps A and B from the inconsistent reads
     (`c6615737…`, `2a143075…`) plus matching dumps C and D, and the
     intended `f9df9a76…` image;
  2. exact programmer command lines, model/firmware, selected VCC/VIO,
     read-mode/speed, and whether READY/BUSY polling/timeouts were logged;
  3. solder/clip state and any ID/CFI readback logs at the time;
  4. c0b60679 source image and both matched dumps (to distinct dead-boot
     dump integrity); and d79/c0 gameplay/menu-theme audio recordings if
     available.
  With those dumps the same `diff`/address-bit classifier can distinguish
  stuck bit, open line, sector-granular, or random errors; until then this
  sub-task stops at `UNDETERMINED`.

## Pin checklist for the user (passive/measurement only)

Do not flash or solder based on this list until raw dumps are reviewed.

1. Dump the full 16 MiB twice from the programmer (and a third time after
   power-cycle); save raw files, SHA-256 them, and diff all pairs against the
   intended image. Keep the bad dumps, not just their hashes.
2. Log programmer model/firmware, exact command line, VCC/VIO, read speed,
   device ID/CFI output (`0001/227E/2221/2201`), and any retries/timeouts.
3. Check continuity/resistance and inspect solder joints for:
   - address pins A22:A0 (`OA` lines from VT18 to flash),
   - data pins DQ15:DQ0, `/CE`, `/OE`, `/WE` (`XRWB`), `/RESET#`,
     `/WP#/ACC`, `BYTE#` strap, VCC, VIO, GND;
   - bridged adjacent pins, lifted pins, cold joints near the flash/I/O
     area; verify the `/RESET#` and `/WP#` 20 kΩ pull-ups around the board.
4. When safe, scope/log during boot: `/RESET#` release, VCC/VIO ramp,
   first address/data cycles at physical `$07FFFC` (reset vector), `/WE`
   activity during `$8000+` mapper writes (should not pulse the flash under
   FWEN=0), and address/data edges on a known boot loop.
5. Report whether errors change with programmer speed/voltage or after
   re-seating the clip; that separates solder/contact issues from a stuck
   bit or address-line fault.

## Verification status

- Fault layer absent: `cvt_strict_digest` passed unchanged
  (`1d5ee0d1…`, 240/240, 0 faults) after WP3; fault flags are new opt-in
  survey options only.
- `cvt_flash_device_test`, `cvt_board_memory_test`: PASS after WP4 CLI
  changes.
