# np_launch11 P0-C: np9 → current np11 byte diff (2026-12-14)

Compared:

- `custom_rom/np_launch9.bin` `fefcfd0b…`
- `custom_rom/np_launch11.bin` `d79e78bf…` (np9 re-base)

Scope: physical `$060000-$080000` and the stock stub region
`$07E9A4-$07EA93`.

## Result over `$060000-$080000`

24 changed ranges, 367 bytes total. The stock stub region has **0** differing
bytes.

| ranges | bytes | purpose | in P0-B dataflow? |
|---|---|---|---|
| `$0682B7-$068310` (11 pointer fields: `B7/BB/C3/C7/D7/E3/EB/EF/F3/F7` + `$06830F`) | 22 | library record title pointers (new title pool / EXP / short titles) | title only, not slot |
| `$068323-$068340` (8 fields) | 22 | diagnostic record title pointers + gids (records 29-36) | records/gids in dataflow; slots unchanged except descriptors |
| `$068900-$068A3D` | 318 | title pool for the new diagnostic/EXP/short titles | no (titles) |
| `$06CEF1`, `$06CEFD`, `$06CF09`, `$06CF15` | 4 | descriptor slot byte 7 for gids 272-275 (diagnostic rows) | yes, descriptor table |
| stock stub `$07E9A4-$07EA93` | 0 | unchanged | n/a |

The library rows keep their np9 gids/descriptors/slots; only their title
pointers changed where a new title was added. The four descriptor changes
are the new diagnostic slots for the P1/P2/A/B/F/G/C/E rows.

## Files outside `$060000-$080000`

- Loader page `$E7E000-$E7FFFF`: new P1/P2 probes, T2 classifier/size,
  signatures, copier, beacon skip for slots 35/36.
- Mapper/payload migrations (UxROM/CNROM JSR repoints, Bomberman copies)
  are the np11 mapper fixes; they are not in the menu dataflow.

## Menu3-only patches: dd40e286 vs np9/current np11

The current np11 is built from np9 and does **not** contain these. Every
site below is byte-identical to np9 in the current bin.

| site | dd40e286 / bed3a20c | np9 / current np11 | purpose |
|---|---|---|---|
| `$07D26E` | `JMP $FDC0` | stock body | icon blit redirect to cursor cave |
| `$07ED2E` | 3× NOP | stock `JSR $EDD3` | remove icon clear |
| `$07ED8F` | `JSR $FDD0; RTS; NOP` | stock continuation | replace icon/sprite blit with cursor cave |
| `$07F866` | `LDA #0; STA $2C; RTS` | stock icon attribute routine | remove icon attribute write |
| `$07FDC0` | cursor cave | `$FF` | `$61==3` flag |
| `$07FDD0` | cursor setup | stock | `$2C` latch, `$03E3`, `$03F1` |
| `$07FE00` | cursor draw | stock | NMI VRAM writes from `$FFxx` |
| `$07E557`, `$07EB4D` | 16 | stock | renderer width |
| `$06E082` | `2F 30 30 30 00 00` | stock | scanline preload table |
| `$0681D3/D4` | `08 08` | `09 09` | list base (renderer only) |
| `$07FF00-$07FF2F` | 8/8 cursor data | 9/9 cursor data | cursor restore tiles/addrs |

The menu3 patch ranges that touch the P0-B variables are the cursor setup
and draw (`$FDD0/$FE00`: `$03E3`, `$03F1`). The descriptor copy itself
(`$E86F-$E93F`) is byte-identical in stock, np9 and np11.

Labels: all addresses/bytes above are IMAGE-PROVEN. The slot effect of the
menu3 patches is INFERENCE/UNDETERMINED; cvt passes 37/37 on dd40e286.
