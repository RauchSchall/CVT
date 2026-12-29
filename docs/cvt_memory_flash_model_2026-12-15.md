# CVT memory interface + Spansion flash model (2026-12-15)

## Scope

Expanded CVT with an explicit board-memory and flash-device layer so candidate
ROMs can be tested offline against the same memory behaviour that produced the
hardware matrix, instead of iterating one flash per hypothesis.

Datasheet: `docs/S29GL512N.PDF` — Spansion **S29GL512N / S29GL256N /
S29GL128N** MirrorBit family (May 2004). The board chip reports
`0x227E 0x2221 0x2201`, matching the S29GL128N x16 device codes.

## Added modules

### `cvt/src/flash_device.hpp` — Spansion S29GL128N

- 16 MiB = 8,388,608 words (x16) = 16,777,216 bytes (x8).
- 128 uniform 64 Kword (128 KiB) sectors; 8-word / 16-byte page read buffer.
- x8 and x16 bus modes with the datasheet unlock/command sequences
  (`0xAAA/0x555` in x8; `0x555/0x2AA` in x16):
  - autoselect (manufacturer `0x0001`; device `0x227E`, `0x2221`, `0x2201`)
  - CFI query (Tables 8–11: QRY/PRI, 128 Mbit size `0x0018`, 128-sector
    region `0x007F`, 8-word page mode `0x0002`)
  - word/byte program with bitwise-AND semantics (no 0→1)
  - six-cycle sector erase and chip erase
  - unlock bypass, reset
  - DQ7 Data# polling and DQ6 toggle while busy
  - full AC timing set from the S29GL128N tables (pp. 88/90/92/95):
    - read: tRC/tACC/tCE, tPACC, tOE, tOH 0 ns, tDF 20 ns, tOEH 10 ns,
      tCEH 35 ns; 8-word/16-byte page-hit latency
    - write: tWC, tAS 0 ns, tAH 45 ns, tDS 45 ns, tDH 0 ns, tWP 35 ns,
      tWPH 30 ns, tOEPH 20 ns, tGHWL 0 ns, tCS 0 ns, tCH 0 ns
    - embedded: tWHWH1 program Typ 60 µs (accelerated 54 µs), tWHWH2
      sector erase Typ 1.0 s, chip erase Typ 128 s (S29GL128N)
    - reset/power: tRP 1 ms, tReady 1 ms, tRH 50 ns, tVCS 50 µs
  - speed presets: `s29gl128n_80ns()`, `s29gl128n_90ns()`,
    `s29gl128n_100ns()` (default 100 ns / 35 ns page / 100 ns tWC, matching
    the 100 ns ordering option); CPU waits are injected in `Machine::step`
    when read latency exceeds the current CPU bus cycle (zero waits at the
    stock 1.8 MHz and 5 MHz clocks; a slow-timing test exercises non-zero
    waits)
  - write cycles closer than tWC are rejected and counted
    (`write_timing_violations()`); `hardware_reset()` enforces tRP and tReady
- Programmed bytes and erased sectors are sparse overlays over the loaded
  16 MiB image; no 16 MiB copy per machine.
- `--flash-speed 80|90|100` selects the speed preset in `cvt`/`cvt_survey`.
- ProgramMemory, CPU video reveals and PCM/DWS fetches now read through this
  device model. Default array-mode reads are byte-identical to the old span
  access, so the frozen stock model is unchanged.

### `cvt/src/board_memory.hpp` — VT18 board memory interface

Separates memory devices/decode from CPU/PPU register logic:

- `SpansionFlash` flash device
- A9 `ProgramMemory` bank mapper
- 4 KiB internal program RAM with explicit decode profile
- 8 KiB extension SRAM `$6000-$7FFF` storage
- 8 KiB cartridge writable CHR window

RAM decode profiles:

| profile | behaviour | evidence |
|---|---|---|
| `full4k` (default) | `$0000-$0FFF` distinct 4 KiB | A9 p.4; stock probe/240 model |
| `mirror2k` | `$0800-$0FFF` mirrors `$0000-$07FF` | **conservative gate model (INFERENCE, not proven)**; used by every pre-flash gate alongside full4k. Reproduces d79 + 1dd2 all-Alien and leaves the stock digest unchanged; the old np9 T1/T2/T3 result is **decode-unreliable** (volume-coded RMS), and 95197d62 count-coded T1 FAIL/T1b FAIL show upper RAM `$0800-$0FFF` is unusable for launch state. |
| `mirror1k` | all 4 KiB repeats modulo 1 KiB | **rejected/degenerate** alias model for menu testing: stock 240 itself faults at menu boot (CPU `$7`) before any row can launch |
| `page0f_alias_07` | only `$0F00-$0FFF` aliases `$0700-$07FF` | fitted to d79; **FALSIFIED** by held-out 1dd2cd8b (predicted launch, hardware all-Alien) |

The profile is selected in `MachineBus` (`BoardMemory& board_memory()`), with
oracle CLI flags `--ram-page0f-alias` in `cvt` and `cvt_survey`.

## Hardware-oracle proofing

`tools/bench/cvt_memory_oracle.py` (CTest `cvt_memory_oracle`) runs CVT
against the hardware observations:

1. **Stock ROM:** `QSS_RetroGamer_stock_rom.bin` boots the menu and launches in default
   and candidate profile; `cvt_working_image_smoke` and launch-return tests
   also pass.
2. **np_launch9 (`fefcfd0b`, hardware-proven):** BOMBERMAN (NROM, slot 4)
   launches its own reset `$C000` under default and under the candidate
   profile. Castlevania (slot 6) works under default and breaks under the
   candidate profile, matching the hardware matrix where NROM/MMC3 worked and
   shim-needing titles failed.
3. **Failed hardware image `d79e78bf` (all rows Alien 3):** default CVT gives
   Contra slot 9 (`game_pc=$F80D`), but under `page0f_alias_07` the d79
   loader's slot save at `$0F18` aliases `$0718`, the following `$0700-$07FF`
   clear zeroes it, and Contra dispatches slot 0 (`game_pc=$E000`, Alien 3) —
   reproducing the hardware failure signature.
4. **T1:** the `page0f_alias_07` profile still passes the old np9 T1 sequence
   (`$0000/$0800/$0FFF` distinct) because T1 never compares `$0700-$07FF`
   with `$0F00-$0FFF`.  The old np9 T1 result was a volume-coded RMS decode and
   is **DECODE-UNRELIABLE** (Addendum 3); the count-coded 95197d62 probe gave
   T1 FAIL and T1b FAIL.  The cvt models `$1000-$1FFF` as open bus are
   INFERENCE from that unreliable old result, not hardware evidence.

**Falsification (2026-12-16):** `page0f_alias_07` was fitted to the d79
all-Alien failure and passed the observations it was fitted to (T1, stock,
np9 rows, d79), but it failed its first held-out prediction: the stock-like
image `1dd2cd8b` does not touch page `$0F` at all, and CVT predicted it
launches correctly under `page0f_alias_07`, while the board launched Alien 3
on every row. It is therefore **FALSIFIED**, not a candidate oracle profile.

`mirror2k` reproduces both d79 and 1dd2 all-Alien and is used as the
**conservative gate model for every pre-flash gate** (together with full4k),
labelled **INFERENCE**, not a proven board profile.  The earlier claim that
the old volume-coded np9 T1 result refuted static mirror2k is withdrawn:
np9 T1/T2/T3 were decoded by a volume-coded RMS amplitude method and are recorded as
**decode-unreliable**; the phone/AAC path distorts amplitude and harmonics.
The count-coded FFT 95197d62 run gave P1 T1 FAIL and T1b FAIL.  See
`docs/cvt_memif_addendum3_results_2026-12-16.md` and
`docs/cvt_memif_addendum_matrix_2026-12-16.md`.

## Tests

```text
cvt_flash_device_test   geometry, IDs, CFI, program AND/polling, erase,
                        x8/x16 sequences, timing
cvt_board_memory_test   full4k vs mirror2k vs page0f_alias_07, T1 sequence,
                        d79 slot-wipe reproduction, flash program visible on bus
cvt_memory_oracle       stock + np9 hardware-good + d79 hardware-fail (T1 no
                        longer treated as hardware-constrained; see Addendum 3)
```

## Launch-slot alias regression gate (2026-12-15)

The hardware-proven `np_launch9` layout keeps the selected slot at `$03FE`,
parameters at `$03F0-$03FF`, and launch blobs at `$0300`.  `1dd2cd8b` moved
them to `$08CE`/`$08C0+`/`$0900`; `--ram-2k` reproduces its slot-0 clear as
a **conservative alias/envelope model (INFERENCE)** for every pre-flash gate,
not as a proven hardware profile.  np9 T1/T2/T3 are decode-unreliable, and
95197d62 T1/T1b FAIL confirmed upper RAM is unusable as independent RAM.
`launch_slot_alias_gate.py` checks the new layout under `full4k` and
`mirror2k` (37/37 handoff slots each; legacy 1dd2 still 36/37 mismatch).  `mirror1k` is retained as a
  gate profile in the model but cannot boot the stock menu (stock 240 faults
  at CPU `$7`), so it is recorded as a degenerate alias model rather than a
  next-image acceptance claim.  The relocated low-RAM builder, per-mapper
  budgets, clear-loop patches and footprint proof are described in
  `docs/cvt_memif_low_ram_layout_2026-12-16.md`.

## 2026-12-16 diagnostic candidate

`custom_rom/np_launch11.bin` (`--beacons`, Addendum 2 diagnostic with
B1–B5) SHA-256
`95197d62ec444fde97986d7b86da4939cf6bc1c493ae84192e16517c4404d166`
was flashed and readback-verified on 2026-12-16; its hardware result is
recorded in `docs/cvt_memif_addendum3_results_2026-12-16.md`.  The fixed
Addendum 3 diagnostic candidate is `custom_rom/np_launch12.bin`
(`9b43e3d554db485d2211cc98cdf591322d754623734e7ddfd1d530169085ba8b`, built
without flashing), and the hardware-proven-rows release candidate is
`custom_rom/np_release_proven.bin`
(`e5e5280effb257a265ccb6990117d02f2e7f66adc33ee31edf140bb2b01699a2`). The earlier `002a4a07` image
carried only B1/B2.  Library-row shim blocks and
state are below `$0800`; the loader dispatch vector is `$03EA/$03EB`;
template bytes live in a loader-visible flash page.  Acceptance (CVT-MEASURED):
verifier PASS 37 rows, launch identity 37/37 default and mirror2k, 29-title
survey 29/29 0 faults default and mirror2k, footprint proof in
`research/evidence/memif_low_ram_footprint_2026-12-16.json`.  The old
`7ef60b17` pre-registration predictions and Task A hypothesis matrix remain
in `docs/cvt_memif_predictions_2026-12-16.md` and
`docs/cvt_memif_addendum_matrix_2026-12-16.md`. The Addendum 2 pre-registered
B1–B5 patterns, including the new `context-mirror2k` hypothesis
(`--ram-decode context-mirror2k`: mirror2k while the menu/loader register
plate holds, full4k after a launch/probe plate), are in
`docs/cvt_memif_predictions_2026-12-16.md`; page0f remains falsified and
context-mirror2k was falsified by the 95197d62 T1b FAIL (it predicted T1b
PASS); static mirror2k is the conservative gate model. The full-image np9↔np11 diff is in
`docs/np9_np11_whole_image_diff_2026-12-16.md`.
