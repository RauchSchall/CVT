# GB_SW flash programming README

## Building the flash utilities

The tools require a Raspberry Pi and the GB flash hat. From this directory:

```sh
cd GB_SW
make
```

This builds `gb_write`, `gb_dump` and `gb_test`.

## Successful setup (2026-12-17)

- Tools: committed `GB_SW` sources from `gitlab.com/richard.george/GB`, commit `60ae9fb` (`GB_SW: add gb_test MCP23017 output walker`).
- Built binaries matched the existing installed tools:
  - `gb_write` SHA-256: `e0acac07b0dc86ed7e0c24534e6d19a61a7123a4981469492efd084f84e30743`
  - `gb_dump` SHA-256: `68376dea8163670ca6bde12860e18c2e3b797f7a81cd8de53caf5823c2ac7aa1`
- Image: `~/GB_SW/np_final.bin`
- Image SHA-256: `ce768558a597786103c4ef2a59166ad5b54cacbdb0f0c7bfe4fc3d1cb87dc001`

## Write command

Used committed `gb_write` with default timings and `--no-id-check`:

```bash
sudo ~/GB_SW_repo/gb_write --no-id-check -y ~/GB_SW/np_final.bin
```

Result:

```text
Done in 202.4 s: 116 sectors unchanged, 11 erased, 12 programmed (762306 words)
```

## Readback verification

Used committed `gb_dump` with default settings into fresh directories:

```bash
mkdir ~/GB_SW/readback_np_final_a && cd ~/GB_SW/readback_np_final_a
sudo ~/GB_SW_repo/gb_dump
```

Matching full readbacks (SHA-256 `ce768558a597786103c4ef2a59166ad5b54cacbdb0f0c7bfe4fc3d1cb87dc001`):

- `~/GB_SW/readback_np_final_a/flash_dump.bin`
- `~/GB_SW/readback_np_final_c/flash_dump.bin`
- `~/GB_SW/readback_np_final_d/flash_dump.bin`

Note: `~/GB_SW/readback_np_final_b/flash_dump.bin` had one transient read word mismatch at byte offset `0x887A7E` (`0x0031` instead of `0x4000`); subsequent full dumps A, C, and D matched the image byte-for-byte.

## Hardware note

The earlier failures were resolved by resoldering the flash connections. No utility source or binary was modified for the successful run.

## 2026-12-20: sector-0 erase failure and DYB protection fix

After fitting the replacement flash, the README write command initially failed
at sector 0 before any sector completed:

```text
sector 0 @ 0x000000: erase failed or timed out (sector protected?)
FAILED. The flash may be partially written; fix the cause and rerun (finished sectors are skipped).
```

`gb_write --id` still returned the expected S29GL128N ID
(`0x0001`, `0x227E 0x2221 0x2201`). Three full `gb_dump` readbacks all matched
each other (`396e636d87a4d30f6d22f86fbd810334a47c9f29571e96a3cc82a45aefe9fee2`).
That readback matched stock `flash_full_16mb.bin`
(`69981acb218a87f1d8586002c754dd29554bf6e454107af3784ac382a6853f08`)
everywhere except the first 16 bytes, which were `00`; the fitted flash was
therefore **not blank or factory-virgin**.

Read-only protection diagnostics (temporary helpers compiled against the
unchanged `gb_write.c` bus primitives; no `gb_write`/`gb_dump` source or binary
was modified) found:

- Schematics tie `WP#/ACC` (pin 16), `RESET#` (pin 14), `VCC` (pin 43),
  `VIO` (pin 29) and `BYTE#` (pin 53) to `+3.3V`, so hardware `WP#` is not
  asserted.
- Lock Register (`555 AA`, `2AA 55`, `555 40`, read at `0x00`): `0xFFFF`
  (factory default; no one-time lock bits programmed).
- PPB status (`555 AA`, `2AA 55`, `555 C0`, read at each sector base): all 128
  sectors read `0x0001` = cleared/unprotected (datasheet note 25).
- PPB Lock status (`555 AA`, `2AA 55`, `555 50`): `0x0000`; with all PPBs
  cleared this does not protect any sector or block DYB changes.
- DYB status (`555 AA`, `2AA 55`, `555 E0`, read at each sector base):
  **86 of 128 sectors read `0x0000` = protected state** (note 25), including
  sector 0. The protected sectors were:
  `0 2 3 4 5 6 8 10 13 15 18 22 23 26 29 30 31 32 33 34 36 37 40 41 42 43 45
  46 49 51 52 53 54 55 56 57 58 59 60 62 64 65 66 67 68 70 72 73 74 76 77 78
  81 82 83 84 86 87 88 90 91 92 94 96 97 98 102 104 105 106 107 108 110 111
  112 113 115 116 117 118 119 121 122 123 126 127`.
- Autoselect Sector Protect Verify (`555 AA`, `2AA 55`, `555 90`, read at
  `sector * 0x10000 + 2`): `0x0001` for exactly those 86 sectors and `0x0000`
  for the other 42 (note 9: `01h` protected, `00h` unprotected).

Root cause: volatile Dynamic Protection Bits (DYB) were set on 86 sectors.
Protected sectors silently ignore erase/program commands (erase polling times
out), even though PPBs are cleared and `WP#` is high. DYB bits survive the
software `F0` reset; only a power cycle/hardware reset clears them when the
Lock Register is unprogrammed.

Fix: cleared the DYB bits on those 86 sectors using the documented Volatile
Sector Protection Command Set (`555 AA`, `2AA 55`, `555 E0`; DYB Clear
`XXX A0`, `SA 01`; exit `XXX 90`, `XXX 00`; reset `XXX F0`). Verification
afterward passed with 0 failures:

- DYB status: all 128 sectors `0x0001` (unprotected).
- Autoselect Sector Protect Verify: all 128 sectors `0x0000` (unprotected).
- Full readback remained byte-identical to the pre-fix dump
  (`396e636d87a4d30f6d22f86fbd810334a47c9f29571e96a3cc82a45aefe9fee2`), so
  clearing protection did not alter flash data.

The README write command was then retried without modifying any utility:

```bash
~/GB_SW_repo/gb_write --no-id-check -y ~/GB_SW/custom_rom.bin
```

Target `custom_rom.bin` SHA-256:
`bd2db04c8ebb7e2c8b84ed63da1535a22b766907d9eb463c1d31dc74891332b7`.
Retry log: `~/GB_SW/write_custom_rom_retry.log`.

Write result:

```text
Done in 1012.8 s: 34 sectors unchanged, 93 erased, 94 programmed (5742050 words)
```

Exit code 0; no failures or protection timeouts in
`~/GB_SW/write_custom_rom_retry.log`.

## Readback verification

Used the committed `gb_dump` with default settings for two independent full
16 MiB readbacks after the write:

- `/tmp/post_custom_rom_read_1.bin`: SHA-256 `bd2db04c8ebb7e2c8b84ed63da1535a22b766907d9eb463c1d31dc74891332b7`
- `/tmp/post_custom_rom_read_2.bin`: SHA-256 `bd2db04c8ebb7e2c8b84ed63da1535a22b766907d9eb463c1d31dc74891332b7`

Both full readbacks matched the target `~/GB_SW/custom_rom.bin`
(`bd2db04c…`) byte-for-byte. The flash now carries `custom_rom.bin`. Flashing and
readback verification are not gameplay verification; no board gameplay result
is claimed here.

## 2026-12-20: custom_rom.bin flash and readback

After the next power-up, the protection check showed Lock Register `0xFFFF`,
0 PPB-protected sectors, 0 DYB-protected sectors and 0 ASV-protected sectors;
no unlock was needed. The pre-write full readback was
`396e636d87a4d30f6d22f86fbd810334a47c9f29571e96a3cc82a45aefe9fee2`
(stock-like minus the first 16 bytes), not `custom_rom.bin`, consistent with a
fresh/replaced flash.

Write command:

```bash
~/GB_SW_repo/gb_write --no-id-check -y ~/GB_SW/custom_rom.bin
```

Result:

```text
Done in 631.3 s: 34 sectors unchanged, 93 erased, 94 programmed (5741835 words)
```

Exit code 0; no failures in `~/GB_SW/write_custom_rom.log`.

## Readback verification

Two independent full 16 MiB `gb_dump` readbacks after the write:

- `/tmp/post_custom_rom_read_1.bin`: SHA-256 `8861a759cb1ff6ce60f4f902ebb625549b7bd16dca5d7df8dc1fea448080287d`
- `/tmp/post_custom_rom_read_2.bin`: SHA-256 `8861a759cb1ff6ce60f4f902ebb625549b7bd16dca5d7df8dc1fea448080287d`

Both matched `~/GB_SW/custom_rom.bin` (`8861a759…`) byte-for-byte. The flash now
carries `custom_rom.bin`. Flashing/readback is not gameplay verification; no board
gameplay result is claimed.

## 2026-12-20: Macronix MX29GL128E replacement and custom_rom.bin flash

The Spansion S29GL128N was replaced with a pin-compatible Macronix
MX29GL128E (56-TSOP). Read-only diagnostics confirmed the Macronix
autoselect ID (manufacturer `0x00C2`, device IDs `0x227E 0x2221 0x2201`)
and clean protection: Lock Register `0xFFFF`, SPB Lock `0x0001` (unlocked),
0 SPB-protected, 0 DPB-protected, and 0 autoselect-protected sectors; no
unlock was needed. Stock `gb_write --id` reads the Macronix ID but rejects
manufacturer `0xC2` because it expects Spansion `0x0001`; use
`--no-id-check`.

The first programming attempt failed at word `0x000010` (data `0x00DD`) with
a DQ6 solder fault (`~/GB_SW/write_custom_rom_dq6_fail.log`). After reflowing the
DQ6 connection, the ID read correctly again and a bit-6 test passed for
`0x0000`, `0x0040`, `0x00DD`, `0x1234`, `0xFFFF`, and `0x00FF`; sector 0 was
erased again. The MX29GL128E has no Unlock Bypass (`0x20`) command, so the
temporary MXIC writer `~/GB_SW/gb_write_mxic` (SHA-256
`c25caebe51546244a2a6e5c74d41e04a925f49ce1997db53718111d4f16bccb1`)
uses standard 4-cycle program or the 32-word write-buffer sequence
(`AA/55/25`, count `N-1` at the sector address, `N` address/data pairs, `29`
confirm at the sector address; poll DQ7 at the last address; Q1=1 abort,
Q5=1 time limit). DQ7 completion is checked before Q1 abort because completed
data words can have bit 1 set. The committed `gb_write`, `gb_dump`, and other
utilities were not modified.

The 32-word write-buffer protocol passed tests for a full 32-word page, a
partial 5-word non-contiguous page, a non-erased `0x1234 -> 0x0034` word,
and erase-all. The integrated writer programmed sector 4 (60,238 words) and
verified it in 8.6 s. The first single-word writer run failed transiently at
sector 4 word `0x0450EF` (target `0x003F`, read `0xFFFF`) after verifying
sectors 0-3 (`~/GB_SW/write_custom_rom_single_fail.log`); isolated cell tests then
programmed `0x0450EF <- 0x003F` and neighbor `0x04512F <- 0x003F` cleanly,
so the cell was not bad. The old single-word writer is kept as
`~/GB_SW/gb_write_mxic_single` (SHA-256
`f07e241d70b80f48a203e070ce023bbb853ae15e0a6a4c4e2a93e85c8f25cf50`;
source `.c` SHA-256
`7cceb4757fd51a22ca4734742efef7d6d9ab970f14205a90542ff5c502ae4b0d`).

The first full write with the write-buffer writer completed with exit code 0
in 1232.5 s: 5 sectors unchanged, 122 erased, 123 programmed (7,327,712
words; `~/GB_SW/write_custom_rom_a21_fail.log`). However, two independent full
`gb_dump` readbacks were byte-identical to each other and did **not** match
`custom_rom.bin`: both had SHA-256
`27e13b4bb10809708849c809f7d1790448cad17eb11143891cb47a84ec2b0508`, while
`custom_rom.bin` is
`46fb31297129d853e4be8edb56fc06adf57e30787e77ebfe79b0285ce83b26cd`.
Analysis showed A21 was stuck high: for every sector `s`, the readback
contained target sector `(s | 32)` (sectors 0-31 mirrored 32-63; sectors
64-95 mirrored 96-127). The writer's per-sector verification passed only
because it used the same stuck-A21 address path. An MCP23017 diagnostic
showed `IODIRB=0x00`, `GPPUB=0x00`, `OLATB=0x00` but `GPIOB=0x80`;
forcing `OLATB` to `0x80` or `0x00` still read `GPIOB=0x80`, and flash reads
were identical for A21=0 and A21=1. This was a hardware solder bridge:
MCP23017 `GPB7` drives net `/A21` to MX29GL128E pin 15, adjacent to pin 14
(`RESET#`) and pin 16 (`WP#/ACC`), both tied to `+3.3V`. Fault notes were
saved as `~/GB_SW/custom_rom_a21_fault_2026-12-20.txt`.

After the user removed the solder bridge, the A21 diagnostic passed:
`GPIOB` bit 7 followed `OLATB` bit 7 (`0x00 -> 0x00`, `0x80 -> 0x80`), the
flash ID still read `0x00C2 / 0x227E 0x2221 0x2201`, and word `0x000000`
(A21=0) read `0x0000` while word `0x200000` (A21=1) read `0x800C`. A fresh
dry-run reported 88 sectors unchanged and 40 sectors to erase/program
(`~/GB_SW/dryrun_custom_rom_retry.log`). The actual retry:

```bash
~/GB_SW/gb_write_mxic --no-id-check -y ~/GB_SW/custom_rom.bin
```

completed with exit code 0 in 469.4 s: 88 sectors unchanged, 40 erased, 40
programmed (2,439,670 words), with no failures, aborts, or protection
timeouts (`~/GB_SW/write_custom_rom_retry.log`).

## Readback verification

Two independent full 16 MiB `gb_dump` readbacks after the retry:

- `~/GB_SW/readback_custom_rom_retry_a/flash_dump.bin`: SHA-256 `46fb31297129d853e4be8edb56fc06adf57e30787e77ebfe79b0285ce83b26cd`
- `~/GB_SW/readback_custom_rom_retry_b/flash_dump.bin`: SHA-256 `46fb31297129d853e4be8edb56fc06adf57e30787e77ebfe79b0285ce83b26cd`

Both matched `~/GB_SW/custom_rom.bin` (`46fb3129…`) byte-for-byte. The flash now
carries `custom_rom.bin`. Flashing/readback is not gameplay verification; no board
gameplay result is claimed.
