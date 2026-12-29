# MMC1/VRC hardware divergence: ranked unmodelled shim/mapper paths (2026-12-16)

No hardware cause is claimed; these are ranked hypotheses with the stock
exercise status and the test needed to discriminate each.  Inputs:
`docs/shim_repair_findings_2026-12-12.md`, `tools/custom_nes/mapper_shim.py`,
`tools/custom_nes/low_shims.py`, `cvt/src/machine_bus.cpp`,
`docs/cvt_memif_flash_model_2026-12-15.md`,
`research/evidence/frozen_model/features/full240_features.json`.

Observed 2026-12-16 on 95197d62: Tetris / Dragon Warrior (MMC1 CHR-ROM)
black; Chip 'n Dale 2 (MMC1) garbled; Contra GS (VRC2b) garbled.  Solar Wars
(CNROM) works.  cvt passes all of them under full4k and mirror2k, so the
divergence is not the RAM alias.

| Rank | Unmodelled/mis-modelled path | Why cvt/hardware may differ | Stock 240 exercise? | Discriminating test |
|---:|---|---|---|---|
| 1 | Legacy mapper compatibility decode of `$8000+` writes when `$410B.D3 FWEN=0` | A9 p.27 says old program method is active when FWEN=0 but does **not** print the destination map. cvt uses an MMC3-shaped inference (`$8000` even→`$4105`, odd→`$2012-17`/`$4107-08` by `$4105&7`; `$A000` even→`$4106`; `$C000/$E000`→timer). Hardware side effects/latency/ignored writes are UNDETERMINED. | **Yes** for legacy writes to `$8000+` (feature `legacy_mapper_write` true; stock `$410B` values 1-5/80 never set D3). Stock proves only that these writes do not corrupt the flash read path. | Probe: after FWEN=0, write `$8000/$8001/$A000/$C000/$E000` patterns and read back every bank/register; compare against cvt map. |
| 2 | Register write side effects/timing of `$4107-$410A` and `$410B` during a shim call | cvt latches bank registers immediately; only counts timing-risk events above flash tACC. The MMC1 shim collapses a serial shift register into one direct write; the VRC shim bursts `$2012-$2017` and toggles `$4105` COMR7. Real hardware may behave differently when code executes from a remapped window or during raster edges; `$410B` PS/PQ2EN/TSYNEN combinations may alter decode. | Stock exercises these registers at launch and in titles, but not the serial-collapse/burst sequences used by the custom shims; no VRC2b stock title exists. | Probe: write each register while executing from each mapped window and read PC/pattern; add a hardware timing sweep around a shim call. |
| 3 | MMC1 mode/CHR/PRG collapse in the compact shim | cvt treats MMC1 PRG modes 0/1/2/3 through one 16 KiB mapping (mode 3 only fully correct); CHR 4 KiB vs 8 KiB mode inferred from `$4105` K / `$4100` state; RMW `$8000` reset semantics are approximated. Stock MMC1 games prove the original serial protocol, not this collapsed model. | Stock exercises real MMC1 mode writes in MMC1 titles (via stock legacy path), not the shim's collapsed single-write translation. | Probe self-tests per MMC1 mode (REG0/REG1/REG2/REG3) with signature bytes in each window, plus reset/bit7 behavior. |
| 4 | VRC2b composite-set mapping and nibble-burst ordering | cvt looks up a 12-entry hash table (`sum & 0x1F`) of traced composite sets and rewrites six windows at the end of a nibble burst; unknown sets use a heuristic fallback. VRC2b hardware exposes eight independent 1 KiB banks and `$4105` COMR7 swap; timing/order of repeated nibble writes and no-match fallback behavior are unproven on silicon. | **No** VRC2b title in the stock 240 image; oracle cannot validate this path. | Probe: step through every traced composite set and an unknown set, reading signature bytes from each CHR/PRG window; report first mismatch and timing. |
| 5 | CHR-RAM / video write path (`$2018` VRWB, `$4105.D5` IVRCH) | T6a/T6b model assumptions are unvalidated by stock (stock never sets VRWB≠0 or IVRCH), and 95197d62 T6a/T6b FAIL contradict cvt as exercised. This explains CHR-RAM UxROM/MMC1 black/garbled cases (Battle Chess, Bionic, Castlevania, Mega Man, Metroid, Maniac Mansion, Indiana Jones, Metal Gear), but **not** CHR-ROM Tetris/Dragon Warrior/Chip 'n Dale 2/Contra GS. | Stock writes VRWB=0 and `$4105` values 0-7 only; path outside oracle. | Corrected T6c/T6d/T6e readback + rendered-tile probe (see `docs/cvt_memif_chr_ram_audit_2026-12-16.md`) plus bank/offset mapping check. |
| 6 | Image-side packing/collision hazards | CHR-RAM title video windows can overlap the loader template physical page `$E00000` (Battle Chess video block 7), and custom CHR snapshots are packed into CHR-RAM video windows; this can mask or create wrong-tile symptoms independent of mapper translation. | Stock packs no custom snapshots into those windows. | Image audit: map every video window against loader/template/menu/PRG ranges; test with a synthetic tile pattern. |

Recommended order before changing shims: test rank 1 and 2 with a small
count-coded probe, then mode/bank self-tests (3/4), then CHR-RAM sweeps (5).
Do not switch per-title models or fit a decode to a result.
