# CVT Spansion flash device model (WP3, 2026-12-15)

Scope: complete the Spansion S29GL128N flash model in
`cvt/src/flash_device.hpp` and connect the VT18 write path/FWEN gating.
Evidence labels: `FLASH-PRINTED` (from `docs/S29GL512N.PDF`, family sheet
27631A4, May 2004), `A9-PRINTED` (`docs/VT18 Data Sheet RevisionA9 _ENG.pdf`),
`IMAGE-PROVEN`, `HW-OBSERVED`, `CVT-MEASURED`, `INFERENCE`, `UNDETERMINED`.

## Device geometry, density and IDs

- `Density` parameter: `gl128n` (16 MiB, 128 sectors, default — matches the
  board-reported `0x227E/0x2221/0x2201` ID evidence), `gl256n` (32 MiB, 256
  sectors), `gl512n` (64 MiB, 512 sectors). Sector size is 64 Kword / 128 KiB
  (Table 4, p.40); page read buffer 8 words / 16 bytes (p.16); write buffer
  max 16 words / 32 bytes (p.17, Table 10 CFI 0x2A=5).
- x8/x16 address modes (`BYTE#`, p.15); x16 word mode uses `A22:A0` word
  addresses; x8 uses `A22:A-1` and byte addresses (Table 1 note 1).
- Autoselect IDs: x16 `0x0001` manufacturer, `0x227E` device cycle 1,
  `0x2221/0x2222/0x2223` density cycle 2, `0x2201` cycle 3; x8 equivalents
  from Table 13. CFI query (`0x98` at `0xAA` x8 / `0x55` x16): QRY/PRI,
  density code `0x0018/0x0019/0x001A`, sector count-1 and interface fields
  from Tables 8-11.

## Command state machine (all tested from datasheet tables)

Implemented and unit-tested with page citations in
`cvt/tests/flash_device_test.cpp`:

- **Array read default:** power-up and `RESET#` put the device in array-read
  mode; no command required (pp.16, 18). `RESET#` (`hardware_reset`) enforces
  tRP/tReady from the AC table.
- **Unlock/command sequences:** x16 `555/AA, 2AA/55`; x8 `AAA/AA, 555/55`
  (Tables 12/13 pp.73/76). Autoselect (`90`), CFI (`98`), reset (`F0`),
  word program (`A0`), sector erase (`80/AA/55/30` six cycles), chip erase
  (`80/AA/55/10`), unlock bypass (`20`, then `A0` program, `80/30` or
  `80/10` bypass erase, `90/00` bypass reset).
- **Write buffer programming (pp.60-63, Tables 12/13):** `25` with sector
  address, `WC` count (max 16 words/32 bytes), address/data loads in one
  32-byte write-buffer page, confirm `29` at sector address. Bitwise-AND
  programming only (no 0→1), abort conditions (different sector/page, bad
  count, wrong confirm) set DQ1=1 and require the 3-cycle write-to-buffer
  abort reset (`AA/55/F0`).
- **Suspend/resume (pp.64-67):** `B0` during program/erase suspends the
  embedded operation (RY/BY# high, DQ6 stops toggling, array reads of
  non-suspended sectors work); `30` resumes and completes. `F0` while
  suspended returns to read/erase-suspend-read state.
- **Status polling (pp.78-84):** DQ7 Data# polling (complement while busy,
  0 during erase, 1 during erase suspend), DQ6 toggle, DQ5 exceeded-timing
  latch (set on attempted 0→1 program; reset required to clear), DQ3 erase
  timer, DQ1 write-buffer abort.
- **Invalid/partial sequences (p.57):** incorrect address/data or improper
  ordering sets the modelled unknown-state latch; writes are ignored until a
  `F0` reset command returns to array read. (Datasheet wording is "may place
  the device in an unknown state"; the latch is an `INFERENCE` that does not
  invent array content.)
- **Power-up write inhibit (p.53):** `power_up(true)` models WE#=CE#=VIL at
  power-up: the first write edge is ignored and the state machine is in
  array-read mode.
- **Timing (pp.88-95):** existing AC timing set retained (read/page/write/
  program/erase/reset); write cycles closer than tWC are rejected and
  counted; READ wait-state injection only when datasheet latency exceeds a
  CPU bus cycle.
- Not modelled (no evidence this board needs it): temporary/persistent sector
  protection/password/Lock Register, SecSi, WP#/ACC accelerated timing,
  RY/BY# open-drain electrical model. `/WP` and `/RESET#` are pulled high on
  the reference drawing (a9a hardware evidence); fitted strap use is
  `UNDETERMINED`.

## VT18 write path and FWEN gating (A9 p.27)

A9 p.27 defines `$410B.D3 FWEN`:

- `FWEN=0`: writes to `$8000-$FFFF` and `$6000-$7FFF` do **not** activate
  `XRWB`; the old program method is active.
- `FWEN=1`: writes to `$8000-$FFFF` and `$6000-$7FFF` activate `XRWB`; the
  old program method is not active.

Stock evidence (`CVT-MEASURED` WP0/WP1): the stock 240 image writes `$410B`
only values `01-05,80` (PS bits / TSYNEN); **D3 is never set**, so stock
never routes a CPU write to the flash command register. The legacy aperture
decoder (inferred MMC3-shaped) handles `$8000+` writes. np9's MMC3 rows
worked on hardware (`HW-OBSERVED`) with ordinary `$8000+` mapper writes under
this default, constraining that those writes must not corrupt the flash read
path.

Model behavior:

- `FWEN=0`: existing legacy aperture path; `flash_device_write_cycles=0`.
- `FWEN=1`: `MachineBus::write` computes the program physical address and
  forwards the write to `SpansionFlash::write_cycle` at the x16 word address
  (`physical >> 1`) with the 8-bit CPU value in the low byte. Because the
  exact VT18 8-bit-CPU / 16-bit-flash data-bus wiring for command writes is
  not printed in A9 (p.27/p.28 only require `$410D D3:D0=$A` for 16-bit
  flash mode), this mapping is labelled `INFERENCE`; the fitted bus width /
  `XD[15:8]` behaviour is `UNDETERMINED`. No stock or tested custom image
  sets FWEN=1, so this path is outside the stock oracle.

## Timing-risk report

`MachineBus::flash_timing_risk_events()` counts events where a mapping-
changing `$4100/$4105-$410B` write (or aperture write through the legacy
path) is followed by a program flash read/fetch before the datasheet
`tACC` (`access_ns`) has elapsed. `cvt_survey` emits
`flash_device_write_cycles`, `flash_timing_risk_events` and `flash_timing`
(`access_ns`, `page_access_ns`) per row.

- Stock 12-title witness (600 frames): 0 flash-device writes, 0 timing-risk
  events at default 100 ns / 35 ns page timing.
- Unit test with a deliberately slow 2000 ns tACC: one risk event after a
  same-cycle bank switch read; normal 100 ns with >=1 CPU cycle (555 ns at
  1.8 MHz / 200 ns at 5 MHz, above the 100 ns access) gives 0. This is a
  report-only diagnostic; no wait-state model was invented beyond the
  datasheet latency vs CPU bus cycle.
- At 1.8 MHz/5 MHz and 100 ns tACC, no CPU bus cycle is faster than tACC;
  PPU dots are ~186 ns, also above 100 ns (5 MHz). The minimum stock latency
  remains governed by CPU bus timing.

## Acceptance and tests

- `cvt_flash_device_test`: geometry/IDs/CFI x8+x16, density geometry,
  program AND/polling, sector erase, x8 program/timing, datasheet AC fields,
  write-buffer program + abort, invalid-sequence reset, unlock bypass +
  power-up inhibit, suspend/resume + DQ5, pin faults/weak cells.
- `cvt_board_memory_test`: FWEN=0/1 write routing, flash-device write count,
  timing-risk counter, existing board-memory oracle tests.
- `cvt_survey` stock 240 strict digest gate (`cvt_strict_digest`): see commit
  verification; expected unchanged `1d5ee0d1…` (240/240, 0 faults).
