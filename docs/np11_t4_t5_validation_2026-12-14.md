# np_launch11 P1: T4/T5 cvt result and shape coverage (2026-12-14, updated)

## T4 after the reorder: fixed in cvt, 16/16 pass

The first reordered T4 run still failed case 0. Case 0 is now a **stock**
shape (`launch_map_240.json`: CURLY MONKEY2):

```text
ps_pq2=$02  cv=$42  group=$70
stock bank_regs: $410B=$02 $4100=$42 $4107=$70 $4108=$71
                 $4109=$72 $410A=$73 $411C=$05
```

The probe's old expected table assumed four consecutive pages for
`ps < 5`. The stock entry's vector page is physical `$8FFFFC` — high bank
4, page `$7F`, not page `$73`. The A9 mapping uses `tpa=$FE` for the
`$C000` window and `tpa=$FF` for `$E000`; cvt's `ProgramMemory` maps those
correctly, so the probe's expected values were wrong.

Fix applied in `tools/custom_nes/probe_gen.py`:

- `_t4_expect()` implements the A9 window mapping (same source tables as
  `cvt/src/program_memory.cpp`): `$8000/$A000` use `$4107/$4108`, `$C000`
  uses `tpa=$FE` for non-PQ2, `$E000` uses `tpa=$FF`, with the page mask
  from `ps` and the high bank from `$4100` (bit5 of `$411C=5` is clear).
- T4 expected values are now derived from that mapping, not four
  consecutive pages.

Result after the fix (cvt P1 `$32` trace):

```text
T4 $32: $10,$0F,...,$01,$00  -> all 16 cases pass
T5 $32: $10,$0F,...,$08, then fail on case 8 (9th case)
```

So **T4 now passes 16/16 in cvt**; `case 0` (stock CURLY MONKEY2 shape)
passes. T4 is interpretable in the session sheet.

## T5 remains UNVALIDATED in cvt

First failing T5 case is index 8:

```text
cv=$17  s2018=$01  chr_base=$00  expected $00
```

T5 sets `$4100=$17`, `$2018=$01`, `$2016=0`, `$2012-$2015=4..7` and reads
`$2007` twice. cvt's CHR read model disagrees for this shape. np9's
hardware T5 passed (`docs/np_launch9_hardware_findings_2026-12-12.md` §2)
with the old shape set; this new shape is **UNVALIDATED**. T5 is marked
UNVALIDATED in the session sheet.

## Shape coverage (published)

The probe JSON carries `probe_shapes` with exact `t4_included`,
`t4_excluded`, `t5_included`, `t5_excluded`.

- **T4**: 8 stock-proven shapes first, then custom shapes; 16 included,
  23 excluded. Case 0 is the first stock shape (CURLY MONKEY2).
- **T5**: known-good library rows (Alien 3, Batman, Bomberman, SMB3,
  Super Mario 1, Tetris) and diagnostic rows (indices 29-36) first; 16
  included, 15 excluded.

The old 2-stock-case cap is gone; stock-proven shapes are guaranteed in
T4. The 16-case cap remains for loader-page budget.

Labels: `$32` trace CVT-MEASURED; stock bank regs/vector IMAGE-PROVEN;
np9 T4/T5 hardware pass HW-OBSERVED; T5 new shape UNVALIDATED.
