# np_launch11 pre-flash sign-off (2026-12-13)

> **SUPERSEDED (2026-12-14, slot0 regression):** current candidate is
> `custom_rom/np_launch11.bin` `d79e78bfde2edcdf1dd9b7c5d63ebb5625f5dbd315c6d548de3ac325041f39d2` (np9 re-base), release `bb7640be423709b804455cf7cabc7140c93612fa82159cd71aab597a423e1b12`.
> See `docs/np_launch11_hw_session_sheet.md` and the `np11_slot0_*` docs.


> **SUPERSEDED (2026-12-13 late):** this document describes an earlier
> np_launch11 build. The single candidate is now
> `custom_rom/np_launch11.bin` SHA-256
> `bed3a20cc50593022841b060da1da60c486a4fc601ef85c75de1dc178eece080`
> with two probe rows and the count/gap T2 classifier. See
> `docs/np_launch11_hw_session_sheet.md` and
> `research/evidence/hw_observations.json` (`np_launch11_probe_fixes_2026_12_13`)
> for the current story. The T2 `$10/$12/$14/$18` size codes below are obsolete.


Candidate: `custom_rom/np_launch11.bin`
SHA-256: `dfe2ab403de8572ffd0ef114728bc7e19249ed7e1adf25df5a0160f605fb7809`

Not flashed. `np_launch9` (`fefcfd0b...`) remains the last hardware-tested
image. All claims below are cvt/static evidence, not silicon.

## What was actually wrong with the UxROM titles

The earlier "fixed-last-bank PRG shape" hypothesis was not the cause. Two
independent bugs were:

1. **The launch path enabled the scanline IRQ.** `LAUNCH_NP6` wrote
   `$4101/$4102/$4103/$4104` all zero. `$4104` is the MMC3-shaped
   *enable* latch (`$E001` odd), so any value, including 0, arms it. The game
   inherited a pending IRQ; when it cleared I, it stormed through the
   last-bank `RTI` and stopped rendering. Indiana was stuck on the copyright
   screen and Mega Man returned to the title.
2. **The UxROM X/Y shim entries pointed inside `shim2`.** `mapper_shim`
   defined `UXROM_X_ADDR/Y_ADDR` twice; the second pair (`+17/+21`) landed in
   the middle of the common body. Indiana's patched `STX/STY $C006` sites
   did `JSR $0F71/$0F75`, executed `ADC`'s operand / `LDA #$27`'s operand as
   an opcode, and faulted.

Fixes:

- Removed the `$4104` write from `LAUNCH_NP6`, `loader_v2.LAUNCH`, and the
  diagnostic launch variants. `$4103` (disable/clear) stays.
- `shimX`/`shimY` are now A- and flag-preserving at `$0F80/$0F89`; the
  builder migrates the two baked Indiana JSRs from `$0F71/$0F75`.

Result: Indiana reaches its in-game HUD, Mega Man reaches stage select and
in-level play, and the same IRQ fix unblocked Ninja Gaiden (stage 1-1),
Dragon Warrior (name entry -> overworld), and Punch Out (Round 1).

## Other changes in this candidate

- MMC1 `apply_prg` mode 2: the old special case wrote `REG3*4`, skipping odd
  8 KiB pages. Modes 2 and 3 now both use the 16 KiB path (`REG3*2/+1`).
  Modes 0/1 stay 16 KiB because the VT18 fixed-last-bank shape cannot make
  `$C000/$E000` follow `$4107/$4108`; this is documented, not silently
  pretended to be 32 KiB.
- The MMC2 (mapper 9) shim is no longer copied: no library title uses it.
- `hw_contract_check` finds the launch blob by its prologue instead of the
  fixed `$E7E1EB` offset, so loader-size changes cannot fall back to the
  stock stub. It now sees the real np_launch11 blob and the removal of `$4104`.

## Menu launch mapping fix (2026-12-13)

np_launch11's menu3 build moved the list to `LIST_ROW=8` /
`LIST_COL=8`. The stock menu's launch path resolves the selected row from
that base; with 8/8 it handed loader slot 0 to every row, so every title
started Alien 3 even though the list and titles were correct.

The fix restores `LIST_ROW=9` / `LIST_COL=9` (the np_launch9 values) while
keeping the menu3 art. The resulting layout and cursor bytes now match
np_launch9 exactly:

```text
$0681D1: 06 01 09 09
$7FF10:  28 68 a8 e8 28 68 68 68
$7FF18:  21 21 21 21 22 22 22 22
```

The list sits 8 px lower/right than the 8/8 placement, but the menu3 screen
is unchanged.

## Gates

- 29-title sweep, default / G3 (`--no-runtime-direct-bank`) /
  `--ram-init=random`: **29/29, 0 faults** (700 frames).
- All 37 menu rows reach and report `menu=ok`.
- Probe row P: 1403 bytes ending `$1F7B`. cvt decodes T3 pass, T6a `$0A`,
  T6b `$0E`, TW2 `$16`, TS `$1A`, **TM1 `$22`**, **TV1 `$26`**, **TC
  `$2A`**, T2 `$18`. TS/TM1/TV1/TC are real UxROM/MMC1/VRC2b/CNROM shim
  self-tests against known signatures; T2 remains the 8 KiB extension-RAM
  map. The probe row copies all four families (mask `$77`).
- CNROM moved from `$0F80` (it overlapped the aperture helper at `$0FA0`)
  to the free `$0C84-$0CD5` gap. Solar Wars' baked CNROM JSRs are migrated.
- The T2 body was moved out of the inline probe to loader-page `$740`
  (copied to `$0800` at run time); the T3/TW2 signature moved to `$810`.
  This freed enough room for TC without adding a 38th menu record.
- `verify_bin_independent.py`: **PASS**, 37 rows.
- `preflash_check.py`: **PASS**.
- `hw_contract_check.py`: **PASS**, blob tail `6cfcff`.
- SRAM contingency: `--sram=4k` faults only Maniac Mansion (`$7EEF`);
  `--sram=8k` passes all eight ext-RAM titles. 8K matches the default model;
  4K needs a Maniac patch and is decided by hardware T2.

## Opt-in: MMC1 cache (not in np_launch11)

- **MMC1 cache/split — opt-in build available.** `build_launch_matrix.py
  --mmc1-cache` builds a compact CHR-only cache variant (only the 8 KiB
  `REG1` path is cached; 4 KiB mode always applies). Shim is 448 bytes,
  ending `$0EC0`, so it still fits before the VRC table at `$0EC0`.
  Tested: five MMC1 titles and the 29-title default/G3/random sweep, 0
  faults; max shim call `544 -> 253`; Metroid `3797 -> 2066` cycles/frame;
  Dragon Warrior frames match the default at 1600/2000/2600. It is **not**
  in np_launch11; the default image is byte-identical (`dd40e286...`).

## Still open

- **9th menu record.** A 38th loader slot and row were built in a throwaway
  image: the loader dispatches it, but the stock menu will not launch record
  index 37 (it launches 0-36). That experiment is **not** in np_launch11. A true
  9th row needs a menu launch-table patch. The free loader-page `$740` gap
  was used for the CNROM test instead, so np_launch11 stays at 37 launchable rows.
- **Full-title renderer.** The stock list is still a 16-column field; the
  short uppercase titles remain the shipped workaround. Expanding it needs
  menu-code reverse engineering.
- **Hardware-only:** T2 4K/8K, T6a/T6b writable CHR window, T3/TW2/TS/TM1/
  TV1/TC actual results, MMC1 `$4109/$410A` legality, final palette/video.

## Reproduce

```sh
cp custom_rom/np_launch6.bin /tmp/opencode/menu3_base.bin
MENU_BASE=/tmp/opencode/menu3_base.bin \
MENU_IMAGE=$PWD/custom_rom/menu3.png \
  python3 out/build_marius_menu.py
python3 tools/custom_nes/build_launch_matrix.py \
  --base /tmp/opencode/menu3_base.bin \
  --out custom_rom/np_launch11.bin
```
