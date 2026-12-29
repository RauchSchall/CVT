# Addendum 3 — after the `95197d62` hardware run (2026-12-16 evening)

Follows addenda 1 and 2. Evidence labels, pre-registration and "no validation by fitting" still apply. Results below are as reported by the user from the FFT-decoded phone recording; verify against the committed observation file once recorded.

## 1. What the run settles

| Item | Status now | Basis |
|---|---|---|
| Launch failures (all-Alien) are RAM-side, not data-side | **Settled (HW-OBSERVED + inference)** | `95197d62` carries the same np11 records/descriptors/titles as the failing `d79e78bf`/`1dd2cd8b`; with slot, params, blobs and loader vector below `$0800` the NROM/MMC3 rows, all Bomberman variants and CNROM (Solar Wars) launch their own titles. Only RAM placement changed. |
| `$0800–$0FFF` is not usable as independent RAM on this board | **Settled for engineering purposes (HW-OBSERVED)**; mechanism is INFERENCE | Slot/state in upper RAM is lost (d79, 1dd2); P1 T1 FAIL and P1 T1b (sentinel-survives-clears, probe context after the register plate) FAIL. |
| Decode is context-dependent (loader state vs probe state) | **Falsified** | The pre-registered `context-mirror2k` predicted T1b PASS; hardware gave FAIL. |
| Static 2 KiB mirror (`mirror2k`) vs unreliable upper RAM | **Open, no longer worth a flash** | B3's page map could not be read (see §2). Everything the project needs is reachable by staying below `$0800`. |
| np9 "T1 PASS" | **Downgrade to UNRELIABLE** | It was a volume-coded beep decoded by RMS; the agent has now shown the phone/AAC path distorts amplitude and harmonics and needs FFT fundamental extraction. Count-coded T1 (this run) is the better measurement. This supersedes my addendum-2 statement that np9 T1 PASS was strong. |
| Flash read integrity at console speed | **Good for the paths tested** | T3 PASS, T4 PASS (np9's T3 FAIL was most likely a probe/SRAM artifact). T5 is not informative (see §3). |
| Ext. SRAM `$6000–$7FFF` | **Real writable 8 KiB RAM (T2 class 4, size 8K)** | HW-OBSERVED this run; np9's probe also executed code from `$6100`. |

Action: make `mirror2k` the conservative gate model for every pre-flash gate (stock digest is unchanged under it; label it INFERENCE, not proven). Remove the "np9 T1 PASS refutes mirror2k" text from `docs/cvt_memory_flash_model_2026-12-15.md` and `docs/cvt_memif_inventory_2026-12-15.md`, and record np9 T2/T3/T1 as "decode unreliable".

## 2. Diagnostics: fix the defects before any further flash

1. **Beep order:** `b_play`/`ext_tone` write `$4003` before enabling `$4015`; the hardware ignores it, so B1/B2/B4 and the B3 page slots were silent. Enable `$4015` first, write `$4003` last (the probe beeps already do this and are audible). Re-add a cvt check that the tone sequence enables the channel before the final `$4003` write.
2. **P2 is invalid:** the B3 sentinels at `$08CE–$0FCE` overwrite bytes inside the P2 high-RAM shim template (`$0ACE`, `$0CCE`, `$0DCE`, `$0ECE`). P2 also still tests the obsolete upper-RAM shim placement. Retarget P2 at the **low** per-title shims or drop it; never let a diagnostic write into another diagnostic's footprint (add a build-time disjointness assertion).
3. **T1 combines several conditions** (`$0800`, `$0FFF`, and the `$1000/$1400/$1800/$1C00/$1FFF` window). T1 FAIL cannot say which. Split into separately reported checks, or at minimum report the index of the first failing check. cvt models `$1000–$1FFF` as open bus, which was inferred from the now-unreliable np9 T1 PASS; do not treat that model as evidence.
4. **T5 FAIL is not informative:** cvt also fails the same case (case 8). Report the index of the first failing case so hardware can show which video-bank shapes fail.
5. Use count-coded beeps only, decoded by FFT fundamental extraction; do not rely on loudness.

## 3. CHR-RAM titles (eight EXP rows) — check before concluding

The reported reading is "T6a/T6b FAIL ⇒ writable CHR window and internal 2K CHR path are broken". Treat as a lead, not a result:
- The stock never sets `$2018` VRWB (CVT-MEASURED, inventory), so the writable-CHR path is UNDETERMINED by the oracle; T6a/T6b expectations come from cvt's own unvalidated model. Audit what T6a/T6b actually compare and whether either uses any address `≥ $0800`.
- Mega Man's text tiles render while logo/character tiles are wrong, and Bionic mixes correct logo chunks with bad blocks. That means uploads **do** land somewhere; a missing window would give no correct tiles. Look for a mapping/size/offset error (which 1K/4K bank the PPU reads versus where `$2007` writes land) rather than "no window".
- A9 p.4 says `X67CSB` (the chip-select for `$6000–$7FFF`) also fires for CPU `$8000–$FFFF` when `OA24=1`. Read A9 pp.11–13 (Tables A3–A6) and the `$2018`/`$4105`/`$4100` register text for whether video fetches with `VA24=1` select the same external SRAM, which would make the 8 KiB SRAM the CHR-RAM. Mark the conclusion INFERENCE until a probe or the stock proves it.

## 4. Shims: the placement strategy is fragile; consider the proven 8 KiB SRAM

`docs/cvt_memif_low_ram_layout_2026-12-16.md` places per-title shim code in "unused" bytes of NES low RAM (including `$00A3–$00B1`, and `$0100–$01FF`, the stack page) and patches each game's startup clear. "Unused" was established from cvt runs of a bounded number of frames. A game that touches those bytes later (levels, saves, deep stack, NMI/IRQ nesting) would crash, and passing the 29-title survey does not rule it out.
- Evaluate placing shim code and state in ext SRAM (`$6000–$7FFF`, now HW-OBSERVED as real RAM, and code execution from it was HW-OBSERVED in np9). Per title, record which `$6000–$7FFF` addresses the game itself uses (several MMC1 titles use PRG-RAM) and place the shim in a region the game never touches; compare the per-title risk with the low-RAM layout and report which is safer.
- For any title that stays in low RAM, require a stronger proof than the 3600-frame survey (static scan of every store that can reach the protected bytes, plus a long randomized-input run) and avoid the stack page for code.
- State outright which titles depend on patched clear loops.

## 5. MMC1/VRC still fail on hardware while cvt passes them

Tetris and Dragon Warrior (MMC1, CHR-ROM): black screen. Chip 'n Dale 2 (MMC1): garbled. Contra GS (VRC2b): garbled. Solar Wars (CNROM) works. cvt passes all of them under both `full4k` and `mirror2k`, so the divergence is **not** RAM alias. Produce a ranked list of what cvt does not model that these shims touch (for example, the legacy-mapper compatibility decode of `$8000+` writes when `FWEN=0`, which the inventory says is present in cvt but whose hardware behaviour is `UNDETERMINED`; register write side effects of `$4107–$410A`/`$410B`; any timing dependence), and for each, say whether the stock exercises it. Do not claim a cause without a test.

## 6. Pragmatic deliverable

The user flashes rarely. Prepare, in addition, a **release candidate containing only rows proven on hardware** (NROM, MMC3, CNROM and the custom boot and menu), built without beacons, with unproven rows removed or clearly marked, and gated under `full4k` and `mirror2k`. Keep the shim-title work separate until it has a hardware result. State exactly which rows are in it and the evidence for each (HW-OBSERVED vs untested).

## 7. Reporting

Same three sections as before. Include a table of every hardware observation to date with the decode method used (volume-coded RMS vs count-coded FFT), so future gates cannot silently depend on an unreliable decode.
