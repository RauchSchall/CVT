> **WITHDRAWN (2026-12-15).** The `$0207 = 0` premise below was not measured
> and is contradicted by the hardware-proven np_launch9 launch chain. The
> all-Alien regression came from the new loader's slot path (`$0F18`/page-3
> clear), not the menu descriptor or page/row variables. This cave patch was
> never flashed and has been removed. See
> `docs/np11_restore_np9_slotflow_2026-12-15.md`.

# np_launch11: slot derived from menu page/row (2026-12-15)

## Hardware problem

`d79e78bf…` (np9 menu/launch chain) still launched Alien 3 for every row on
silicon: the menu's 8-byte descriptor copy leaves `$0207 = 0` on hardware,
and the loader read `$0207` as the slot.  The menu's visible list/cursor is
driven by its page/row variables (`$0385` page, `$03D3` row), which are
correct — the user sees the right title and cursor — but the launch routine
clears page 3 (`$0300-$03FF`) right after copying the descriptor, destroying
those variables before the loader can read them.

## Fix: derive the slot from the menu page/row before the clear

Two small patches are applied by `patch_slot_from_row()` in
`tools/custom_nes/build_launch_matrix.py`:

1. **Menu cave** at CPU `$F920` (physical `$7F920`, pre-swapped opcodes,
   executed before the page-3 clear at `$E90A`):
   ```text
   LDA $0385 ; page
   STA $0200
   LDA $03D3 ; row
   STA $0201
   LDA #$00
   TAX
   RTS
   ```
   The `LDA #0; TAX` at `$E90A` is replaced by `JSR $F920`; the cave
   reproduces those instructions before returning to the page-3 clear loop.

2. **Loader cave** at CPU `$F228` (loader page offset `$1228`):
   - `loader_v2`'s slot read at `$E019` (`LDA $0207`) is replaced by
     `JSR $F228`;
   - the cave computes `record = page*6 + row`;
   - records 0-28 map directly to slots 0-28;
   - records 29-36 use the 8-byte table
     `[35,36,30,31,32,33,34,29]` (P1, P2, A, B, F, G, C, E).

The loader no longer depends on the menu's descriptor slot byte `$0207`.
The only remaining `$0207` read is the early row-A harden-control check
(`CMP #$1e`), which affects only the optional hardening branch.

## Verification (cvt)

- Menu cave/JSR and loader cave disassemble as intended; cave regions were
  free `$CC`/`$00` fill before patching.
- launch identity gate: **37/37** (library rows reach expected reset vectors;
  diagnostic rows dispatch their own slots).
- independent verifier: PASS (37 rows); preflash: PASS; hw_contract: PASS;
  launch contract gate: PASS; 29 custom titles: 29, 0 faults.
- Rebuild is byte-identical.

## Images

```text
diagnostic: custom_rom/np_launch11.bin
  02eb97156f6c1c6afeaee7eefb7f02f1416bfbdcad1cff866851b57aa63901dd
release (no beacons):
  e4b441e98d5ea87aeda3c1d9dd87ecd1bbc7c6e84f86f356cf653f8c0dbe04ff
```

The chip currently holds `d79e78bf…` (fails all-Alien); flash
`02eb9715…` to test the new slot derivation.
