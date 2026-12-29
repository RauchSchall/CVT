# np_launch11: `e6c58c13` loader differences from np_launch9

**Corrected 2026-12-16 (Addendum 2 §1.6).** The earlier title and final
sentence called `e6c58c13` an "exact np9 slot flow restored" image. That was
not exact: `e6c58c13` restored the low slot address and page-3 preservation,
but it kept several other loader differences from np_launch9 (full high-tail
clear, K-byte load, expanded shim-state stores, longer loader/probe code).
`e6c58c13` has **no recorded gameplay result** (UNTESTED; chip overwritten by
`1dd2cd8b`). Do not use it as a proven "np9 loader + new data" control.

## Log check: np_launch9 worked on hardware

The hardware corpus (`research/evidence/hw_observations.json`,
`np_launch9_hardware_matrix`) and
`docs/np_launch9_hardware_findings_2026-12-12.md` record that
`np_launch9.bin` (`fefcfd0b…`) mapped rows correctly on silicon:

- ALIEN 3 (row 1), BATMAN (row 2), BOMBERMAN (row 5), SUPERMARIO 1 (row 27),
  SUPERMARIO 3 (row 28), the Bomberman variants (rows 30–33, 35) and
  Lode Runner via row 36 all **launched their own titles** (HW-OBSERVED).
- **Addendum 3 correction:** the old T1/T2/T3 volume-coded RMS decode is
  DECODE UNRELIABLE; 95197d62 count-coded T1 FAIL/T1b FAIL supersede it.
  Historical note: the probe row (row 34) ran and beeped T1/T4/T5. T1 PASS was recorded as a strong real
  alias test; T2 and T3 failed and are **fail, unresolved** (never
  re-measured).
- The non-working rows were the shim-needing mappers (MMC1/UxROM/VRC/CNROM),
  not the menu or slot mapping. Those failures are caused by the documented
  image-side shim translation bug and are not RAM-decode evidence.

## Loader differences (verified from source/images)

| loader feature | np_launch9 (`41536991`, works) | d79e78bf (`e6ff4fd3`, HW all-Alien) | e6c58c13 (`3f190715`, UNTESTED) |
|---|---|---|---|
| slot save | `LDA $0207; STA $03FE` before clears | `LDA $0207; STA $0F18` before clears, copied back later | `LDA $0207; STA $03FE` before clears (same as np9) |
| page 3 | preserved; blob at `$0300-$03C9` | cleared `$0300-$03FF`, then slot restored from `$0F18` | preserved (same as np9) |
| high RAM `$0F00-$0FFF` | **not** cleared as a block; only the mask-gated shim-state bytes (`$0F00-$0F06`) are initialized | full `$0F00-$0FFF` clear | **full `$0F00-$0FFF` clear** (not np9) |
| K-byte load | none | added `LDA $F200,X / STA $0F0C` | same added K-byte load (not np9) |
| shim-state stores | 7 writes (`$0F00-$0F06` state layout) | expanded state initialization | expanded to `$0F07-$0F0B`, `$0F10-$0F17`, `$0F30-$0F32`, `$0F40-$0F57` (47 stores including `$0F03=$0C`, `$0F31=$01`; ~40 more than np9) |
| dispatch | `$03FE`; vector `$03FA/$03FB` | `$03FE` restored from `$0F18`; `$03FA/$03FB` | `$03FE`; `$03FA/$03FB` |
| loader main / code | compact np9 loader | longer (`$0F18` copy-back, clear, K/state, beacon-skip logic) | longer still (full high clear, K/state, new probes/T2/copy logic); not byte-identical to np9 |
| launch/probe/menu data | reference | np9 menu/art/stub and library rows share bytes | retains np11 new probes/T2/short titles/mapper fixes, so not an np9 image |

cvt cannot distinguish the `d79e78bf` differences (all pass 37/37 in cvt at
the time), so the exact hardware fault is **UNDETERMINED**; every one of the
differences above is a suspect, not only the `$0F18` alias. `e6c58c13`
restored only the slot/page-3 part; it still cleared the full high tail,
loaded the K byte, expanded shim state, and had longer main/probe code.

The 2026-12-16 low-RAM layout supersedes this history: all library shim
code/state, launch blobs and parameters are below `$0800` (with the loader
dispatch vector at `$03EA/$03EB` and template bytes in flash page
`$E00000`); see `docs/cvt_memif_low_ram_layout_2026-12-16.md`. The whole-image
np9↔np11 byte diff (confirming rows 0–28 menu code/descriptors/dispatch/
routines identical) is in `docs/np9_np11_whole_image_diff_2026-12-16.md` and
`research/evidence/np9_np11_whole_image_diff_2026-12-16.json`.

## Historical fix note (e6c58c13, retained for the record)

`tools/custom_nes/loader_v2.py` at `3f190715` changed the slot flow to:

1. after the shared harden block, copy `$0207` to `$03FE` **before any clear**;
2. compute the shim mask from `$03FE`;
3. clear pages 0, 1, 2 and 4–7; **do not clear page 3**;
4. **still** clear `$0F00-$0FFF`, copy the launch blob to `$0300`, and copy
   shims/state (unlike np9);
5. **still** load the K byte from `$F200,X -> $0F0C` and use the expanded
   shim-state stores (unlike np9);
6. dispatch via `$03FE`.

The experimental page/row cave patch (`patch_slot_from_row`) and the
misleading `$0207 = 0` cause claim were removed/withdrawn. The np9 menu launch
code and stock stub were retained.

## Historical verification (e6c58c13)

- launch identity gate: **37/37** (diagnostic and release).
- independent verifier: PASS (37 rows); preflash: PASS; hw_contract: PASS;
  launch contract gate: PASS.
- 29-title cvt survey (700 frames, default model): **29 titles, 0 faults**.
- Probe metadata at that time: P1 (`BOARD PROBE MEM`, slot 35) and P2
  (`BOARD PROBE SHIM`, slot 36) present; P1 1072 + P2 454 bytes at loader
  page `$1900`, ends `$1EF6`; T4 includes the corrected 16 cases.
- Library menu path: launch code `$E86F-$E93F`, stub `$E9A4-$EA93`, record
  gids/descriptors 0–28 and dispatch tables/routines matched np_launch9.

## Historical images (e6c58c13)

```text
diagnostic (--beacons): custom_rom/np_launch11.bin
  e6c58c136de9dfc0e9da8092ed3f553becd6dfc533bbb3573f96364b189fd3e2
release (no beacons):
  d85658ac097f94c5667d26954e0dea9f71ad5b35332d492118ad64b8d367d8fb
```

The diagnostic image was flashed and two `gb_dump` readbacks matched
`e6c58c13…`, but **no gameplay result was recorded**; it is **UNTESTED** for
mapping. Label: flash verification is HW-OBSERVED; gameplay mapping is
UNDETERMINED. It was **not** an exact np_launch9 flow restoration.
