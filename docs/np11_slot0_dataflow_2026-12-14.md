# np_launch11 P0-B: START → `$0207` dataflow (2026-12-14)

Sources:

- stock 240-in-1 `QSS_RetroGamer_stock_rom.bin` (the hardware oracle), reset block
  `$78000-$7FFFF` decoded with the swap45 transform;
- cvt launch trace on `dd40e286` launching Contra (record 9), with PC and
  write logging;
- `tools/custom_nes/launch_identity_gate.py` and the survey manifest.

Labels: IMAGE-PROVEN for bytes read from the image; CVT-MEASURED for trace
values; INFERENCE where a runtime value is assumed; UNDETERMINED where the
input/cursor routine was not fully decoded.

## Table

| item | stock ROM mechanism | np_launch9 | np_launch11 (current) | evidence |
|---|---|---|---|---|
| row/page state | `$0385` = page, `$03D3` = row (survey navigation reads these) | present | present | CVT-MEASURED |
| cursor/selection index | `$03E3` indexes `$03E5` and `$0122`; cvt launch has `$03E3 = $FF` | present | present | IMAGE-PROVEN (`$E883-$E88C`), CVT-MEASURED |
| selection tables | `$03E5+$03E3` and `$0122+$03E3` supply the low/high address offset; at `$03E3=$FF` these are `$04E4` and `$0221` | same | same | IMAGE-PROVEN + CVT-MEASURED |
| pointer base | `$E874-$E881`: `LDA $03DE / ASL A / TAY / LDA $81A0,Y / LDA $81A1,Y` → `$60/$61` | same | same | IMAGE-PROVEN |
| pointer offset | `$E892-$E8D7`: two `ASL $03DF / ROL $03F0`; pointer base `$80 + $03F0`, low `$03DF`; reads `($62),Y` into `$66/$67` | same | same | IMAGE-PROVEN + CVT-MEASURED |
| bank window | `$E8DE-$E8E2`: `LDA #$36 / STA $08 / STA $4107` maps page `$36` at `$8000`; high bank `$4100` is **not** set here | same | same | IMAGE-PROVEN; `$4100=0` is CVT-MEASURED, hardware UNDETERMINED |
| descriptor table | physical `$06C22A + 12*gid`, 12 bytes; descriptor byte 7 is the loader slot | same table; gids 240-276 | same table; new records/descriptors | IMAGE-PROVEN |
| record table | `$0682AF + 4*row`: title pointer low/high, gid low/high | 37 rows | 37 rows (29 library + 8 diag) | IMAGE-PROVEN |
| list count | `$0681CD` = 37 | 37 | 37 | IMAGE-PROVEN |
| descriptor copy | `$E8F2-$E8FA`: `LDA ($66),Y / STA $0200,Y / INY / CPY #8 / BCC` | same | same | IMAGE-PROVEN |
| descriptor byte 7 | copied to `$0207` by `$E8F4` | descriptor byte 7 | descriptor byte 7 | IMAGE-PROVEN + CVT-MEASURED (`$0207=9`, PC `$E8F4`) |
| loader entry | `$E002`: `LDA $0207` → `$0F18` → `$03FE` → dispatch `$E840/X`, `$E880/X` | same contract | same contract | IMAGE-PROVEN |

## What the stock ROM says about the 8/8 claim

The `LIST_ROW/LIST_COL` bytes at `$0681D3/$0681D4` feed the **list renderer**
(the cursor/list base). No instruction on the `START → $0207` path in the
disassembly reads `$0681D3/$0681D4`; the descriptor slot comes from
`$06C22A + 12*gid + 7`, reached through `$03E3/$03E5/$0122`, `$81A0`, and
`$66/$67`.

cvt confirms this: `dd40e286` (8/8) passes the 37-row launch-identity gate
37/37, and `bed3a20c` (9/9) also passes 37/37, while both launched Alien 3
on hardware. The d3ae775f claim that 8/8 resolved the selected row to slot 0
is **not supported** and is withdrawn.

## np9 vs np11 differences

- Menu launch code at `$E86F-$E93F` is byte-identical in the stock 240
  image, np9 and the current np11 (IMAGE-PROVEN).
- Stock stub `$E9A4-$EA93` (physical `$07E9A4-$07EA93`) is byte-identical in
  np9 and current np11 (0 differing bytes).
- np9 and current np11 differ only in record title pointers, the title pool
  at `$068900-$068A3D`, and four diagnostic descriptor slot bytes
  (`$06CEF1`, `$06CEFD`, `$06CF09`, `$06CF15`); see the P0-C diff.
- `dd40e286`/`bed3a20c` add the menu3 cursor/icon/renderer patches; np9 and
  current np11 do not carry them.

## What is still UNDETERMINED

How the menu input handler writes the `$03E5/$0122` selection entries from
`$0385/$03D3`, and the hardware value of `$4100` at the descriptor copy.
Both are required to explain the silicon `$0207=0`; neither is modelled by
cvt today.
