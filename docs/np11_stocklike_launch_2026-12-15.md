# np_launch11: stock-like launch/memory layout (2026-12-15)

## What changed

Rebuilt `np_launch11` from the hardware-proven `np_launch9` base with the
loader and high-RAM layout aligned to the stock submenu:

- **No page-3 code/state.** The launch blob and diagnostic variant blobs now
  execute from `$0900-$09EF`; `$0300-$03FF` is cleared like the stock stub and
  remains zero when a game starts.
- **No `$0F00-$0FFF` use.** Loader parameters, slot/mask, shim state, K byte,
  UxROM, aperture, VRC state and shadow bytes live in `$0800-$08BF/$08C0-$08CF`
  (safe high RAM `$0800-$0EFF`). Nothing reads or writes page `$0F`.
- Loader params/slot: `$08C0-$08CF` (`ps, group, cpu_video, s2018, prg0,
  prg1, chr_base, mirror, reset_lo, reset_hi, vector_lo, s201a, mask,
  chr_ram, slot`).
- Shim/state map: state `$0800-$080C`, VRC shadows `$0830-$0832`, VRC
  state `$0840-$085C`, UxROM `$0860-$0891`, aperture `$08A0-$08BE`, VRC code
  `$0A20`, VRC fallback `$0C00`, CNROM `$0C84`, MMC1 `$0D00-$0EB4`, VRC
  table `$0EC0-$0EFF`.
- The loader writes the stock stub's launch register plate
  (`$4100,$4107-$410B,$411C=$05,$4139,$413F,$2018,$201A`) plus the required
  NES setup, maps the selected slot directly from the menu descriptor
  `$0207`, and jumps through `$FFFC` to the game.
- Payload migrations updated for the new addresses: UxROM/CNROM JSR targets
  and Contra's three baked VRC bank-shadow reads (`LDA $0F30 -> LDA $0830`.

## Verification

CVT under **both** the default A9 full-4K model and the hardware-fitted
`page0f_alias_07` profile:

| gate | default | alias profile |
|---|---|---|
| launch identity (diagnostic) | 37/37 | 37/37 |
| launch identity (release) | 37/37 | 37/37 |
| 29-title survey, 700 frames | 29/29, 0 faults | 29/29, 0 faults |
| independent verifier | PASS 37 rows | PASS |
| preflash_check | PASS | PASS |
| hw_contract | VERDICT PASS | PASS |
| launch contract gate | PASS | PASS |

P1/P2 cvt probe decode: P1 T1/PASS, T2 class4, T6a/PASS, T6b/PASS, T3/PASS,
T4 16/16 PASS, T5 FAIL (known cvt-only unvalidated case); P2
TW2/TS/TM1/TV1/TC all PASS.

## Images

```text
diagnostic (--beacons): custom_rom/np_launch11.bin
  1dd2cd8bf4aad5aa3603bb52df8339866c44fa28b22be31b43e83365c31d2668
release (no beacons):
  a93b19ee7c22e793c36c6e1b938fdc70cad0ed0c5056ce09ae68e4d8d4563133
```

Diagnostic image flashed with `gb_write -y`: 122 sectors unchanged, 1 erased,
6 programmed (62,618 words). Two `gb_dump` readbacks both matched
`1dd2cd8b...`.

Labels: gates CVT-MEASURED/IMAGE-PROVEN; flash HW-OBSERVED; gameplay pending.
