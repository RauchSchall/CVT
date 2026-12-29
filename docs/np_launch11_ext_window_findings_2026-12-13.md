# np_launch11 extension-window calibration (2026-12-13)

Tool: `tools/custom_nes/ext_window_gate.py`  
Image: `custom_rom/np_launch11.bin` SHA-256
`bed3a20cc50593022841b060da1da60c486a4fc601ef85c75de1dc178eece080`  
Default model: `a9` (unchanged).

## Results

| model | stock titles | custom 29 | verdict | label |
|---|---|---|---|---|
| `a9` (default) | 240/240 menu, 0 faults | 29/29 menu, 0 faults | SURVIVOR | CVT-MEASURED |
| `ram8k` | 240/240 menu, 0 faults | 29/29 menu, 0 faults | SURVIVOR | CVT-MEASURED |
| `alias4k` | 0/12 menu | 1/29 menu | **REFUTED** | CVT-MEASURED |
| `open00` | 12/12 menu | 29/29 menu, 3 faults | **REFUTED** | CVT-MEASURED |
| `openff` | 0/12 menu | 1/29 menu | **REFUTED** | CVT-MEASURED |
| `openbus` | 0/12 menu | 1/29 menu | **REFUTED** | CVT-MEASURED |
| `flash-alias` | 0/12 menu | 0/29 menu | **REFUTED** | CVT-MEASURED |

The stock column for the refuted rows is a 12-title witness subset: one
failure is enough to refute a model, so the full 240 run was stopped.
`a9` and `ram8k` are the only survivors and are storage-identical in cvt
(both an 8 KiB external array); the difference is only the `$410D`
availability gate.

`alias4k` is the leading hypothesis in the prompt, and it is refuted here:
SMB3 (`SUPERMARIO 3`) fails the menu (`menu_ok=false`) and places the
machine at `$F861`/`$F863` with the model warning path, exactly as a
zero-page/shim-state corruption would. `CRYSTAL BALL` on the stock image
fails the same way. A plain `$6000+x -> internal (x & $0FFF)` map cannot be
the board's wiring.

`open00` passes the menu but faults `CONTRA GS`, `DRAGON WARRIOR` and
`MANIAC MANSION`. Those three are not proven good on silicon (Contra GS
failed on np9; the other two are untested), so this is a "these titles need
real RAM here" observation, not the calibration proof. The calibration
proof against open models is the np9 probe executing from `$6100`
(HW-OBSERVED).

## Custom-title access report (a9 and ram8k identical)

Only six of the 29 titles touch `$6000-$7FFF` in the first 80 post-launch
frames:

| title | reads | writes | address bands | alias4k lands on |
|---|---|---|---|---|
| BIONIC COMMANDO | 0 | 8,192 | `$6000` | internal `$0000` (zero page) |
| CONTRA GS | 8 | 8 | `$6000` | internal `$0000` (zero page) |
| DRAGON WARRIOR | 1,608 | 49 | `$6000` | internal `$0000` (zero page) |
| MANIAC MANSION | 2 | 5 | `$6F00`, `$7100`, `$7200` | `$0F00` (shim state), `$0100` (stack) |
| METROID | 161 | 11,425 | `$7F00` | internal `$0F00` (shim state) |
| SUPERMARIO 3 | 0 | 8,196 | `$7900`, `$7F00` | internal `$0900`, `$0F00` |

SMB3 over 3600 frames: 111,987 reads / 71,246 writes. The `alias4k` column
is why the model fails even before the menu: the titles that work on
silicon would overwrite their own zero page, stack or the MMC1/VRC shim
state.

## What this means for P1/T2

- The hardware window is almost certainly **real writable RAM** (class 4),
  independent of `$0000-$0FFF`; the package (on-die or external) is not
  determined. It is not an internal alias (class 3), open bus or a flash
  alias. cvt now models `$1000-$1FFF` as open bus (INFERENCE); stock
  240/240 and custom 29/29 stay green.
- `alias4k` is removed as a lead. If T2 reports class 3 on the board, the
  cvt model and the game evidence above are both wrong and the alias must
  be re-examined; class 4 supports the survivors.
- Size (4K vs 8K) is not distinguished by the classifier. Maniac's 4K
  patch in cvt remains the tiebreak; the prompt's old `$14/$18` size codes
  are gone.

Labels: CVT-MEASURED for every run above; the "what this means" section is
INFERENCE until P1/T2 is heard on the board.
