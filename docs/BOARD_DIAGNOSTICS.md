# VT18 board diagnostic ROMs

These are real-board experiments for items the 240 title image cannot settle.
Each ROM should display a large pass/fail pattern, then hold the result until
reset. None of these diagnostics should be added as selectable emulator
behavior.

| item | smallest useful test | expected on-screen output |
|---|---|---|
| `$2002.D7` and vblank duration | In a tight loop, read `$2002` repeatedly across the expected vblank interval; separately compare a read before and after the first vblank read. Count scanlines with D7 set. | Print the observed D7 transition line and whether reading it changed the following sample; show the measured duration as a bar. |
| NMI re-enable during vblank | Disable NMI, wait for vblank, enable it during vblank; repeat with a `$2002` read immediately before enabling. Count NMI entries. | Four counters: no-read/enable, read/enable, each repeated after a second vblank. |
| Scanline IRQ timing | Program a one-shot timer and toggle a border color at the first handler instruction; repeat with reload and acknowledge writes at chosen dots. Capture line and dot with a calibrated CPU loop. | Horizontal color marks show assertion dot and reload/ack effects; print line/dot counters. |
| Clock IRQ reset and `$4015` side effects | Cold boot with IRQ enabled, then read `$4015` at controlled points; compare IRQ counts with and without the read. | Separate IRQ counters for reset-start and read/no-read trials. |
| Sprite-0 hit dot and overflow | Move two overlapping opaque sprites across a known opaque background; vary X, Y, and the ninth sprite while reading `$2002` each dot/line. | A pixel grid marks the first reported hit and overflow line for each position. |
| Opcode scramble on RAM code | Copy a tiny routine containing known affected opcodes into RAM, run it once after programming each `$411C` scramble mode, and compare its writes with the same routine in flash. | Distinct pass/fail color for each mode and execution location. |
| `$6000` SRAM size/aliasing and `$1000-$1FFF` RAM mirror | Write address-tagged values at `$6000`, `$7000`, `$7FFF`, then test aliases; repeat with `$0000`, `$0800`, `$0FFF` versus `$1000`, `$1800`, `$1FFF`. | Show each address pair as equal/different and retain the result table. |
| Open bus | Load a known byte onto the data bus, then read each unimplemented/open-bus address class without an intervening driven read. Repeat after reset and after writes. | Hex values for each class and phase. |
| Power-on RAM/OAM/palette contents | Cold power-cycle repeatedly without clearing memory; sample selected RAM, OAM, and palette locations before writing them. | A compact hex dump per cold boot, with any stable versus variable bits highlighted. |
| BG pixel 0 and sprite priority | Render one background tile with pixel 0 and distinct palette entries, then overlap two opaque sprites with distinct colors and reverse their OAM order. | One large sample of BG color plus two side-by-side overlap results. |

For U9a, photograph the 16 discriminating titles at the same checkpoints
used by the before/after emulator captures. Preserve raw photographs and the
ROM revision used so the on-board result can be compared directly.
