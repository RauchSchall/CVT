# np_launch11 P0-D: cvt failure reproduction and regression gate (2026-12-14)

## 1. dd40e286 under cvt

`dd40e286` (8/8 menu3, hardware-observed all-Alien) was extracted from git
blob `a3427908…` and run through `launch_identity_gate.py`. It passes
**37/37**: every row resolves to its own slot and (for library rows) its own
reset vector. Per-row result:

```text
row gid slot obs reset game_pc
  0 240   0   0  $E000 $E000      19 259  19  19  $FE00 $FE00
  1 241   1   1  $FFF6 $FFF6      20 260  20  20  $E471 $E471
  2 242   2   2  $C000 $C000      21 261  21  21  $FFDA $FFDA
  3 243   3   3  $FFE0 $FFE0      22 262  22  22  $FFB0 $FFB0
  4 244   4   4  $C000 $C000      23 263  23  23  $FC99 $FC99
  5 245   5   5  $FFF0 $FFF0      24 264  24  24  $FF76 $FF76
  6 246   6   6  $C008 $C008      25 265  25  25  $C30B $C30B
  7 247   7   7  $FFEA $FFEA      26 266  26  26  $8000 $8000
  8 248   8   8  $FFE0 $FFE0      27 267  27  27  $FF40 $FF40
  9 249   9   9  $F80D $F80D      28 268  28  28  $FF00 $FF00
 10 250  10  10  $FFD8 $FFD8      29 270  30  30  $C000 $C000
 11 251  11  11  $C184 $C184      30 271  31  31  $C000 $C000
 12 252  12  12  $8258 $8258      31 274  34  34  $C000 $C000
 13 253  13  13  $C014 $C014      32 275  35  35  $C000 $C000
 14 254  14  14  $C000 $C000      33 276  36  36  $C000 $0000*
 15 255  15  15  $FF94 $FF94      34 272  32  32  $C000 $C000
 16 256  16  16  $C008 $C008      35 273  33  33  $C000 $C000
 17 257  17  17  $C001 $C001      36 269  29  29  $E1B0 $E1B0
 18 258  18  18  $FFB0 $FFB0
```

`*` probe row; diagnostic rows pass by slot (the probe's first game fetch is
not a reset vector).

Conclusion: **cvt launches every row correctly on the known-failing 8/8
image**. cvt has no model of the silicon failure, and the 8/8 theory has no
support.

## 2. cvt-vs-board checks

All tests below used dd40e286 launching Contra (record 9), checking the
loader slot through `--handoff-log`. Default result is `slot=9,
game_pc=$F80D`.

| check | values | result |
|---|---|---|
| START hold | 1, 3, 5, 10, 20, 40 frames | all slot 9 |
| settle after row move | 0, 1, 2, 3, 5, 10, 20, 40 frames | all slot 9 |
| power-on RAM | `ff`, `aa`, `55`, `random:{1,2,3,42,999}` | all slot 9 |
| timing | scanline offset ±5/±10/±20; CPU skew ±5% | all slot 9 |
| bank/inference flips | tsyn 410b/4101/both; 411c keep/on/off; d5-from-write; a000-invert; ppu-read-open-bus; no-external-chr-ram; strict-aperture; G3 | all slot 9 |
| refuted RAM mirrors | `--ram-2k`, `--ram-mirror-0800` | dd40 slot 0, but np9 does not reach the handoff; both models are REFUTED-BY-HW by np9 T1 (4 KiB RAM, no mirror) |

No non-refuted cvt model or input pattern reproduced the silicon failure.

## 3. Regression test

`tools/custom_nes/launch_contract_gate.py` enforces the P0-E fallback
contract:

1. the menu3-only patches must be absent (the menu code/art/tables must be
   the np_launch9 bytes at the ten patch sites); and
2. the 37-row launch-identity gate must pass.

It is a **contract gate**, not a hardware emulation: it encodes the fallback
requirement that the image use np9's proven menu chain, because cvt cannot
reproduce the hardware fault.

Results:

| image | menu contract | identity | gate |
|---|---|---|---|
| dd40e286 (8/8 menu3) | FAIL | 37/37 | **FAIL** |
| np_launch9 | PASS | 37/37 | **PASS** |
| bed3a20c (flashed menu3 9/9) | FAIL | 37/37 | **FAIL** |
| d79e78bf (current np9 re-base) | PASS | 37/37 | **PASS** |

Run:

```sh
python3 tools/custom_nes/launch_contract_gate.py --rom IMAGE
```

Per the document, no image is called launch-gated on silicon without a
hardware result; this gate gates the P0-E fallback contract and the cvt
launch identity.
