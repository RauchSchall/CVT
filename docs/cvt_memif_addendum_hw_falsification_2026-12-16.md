# cvt memory-interface — addendum after two more hardware results (2026-12-16)

Addendum to `cvt_flash_memory_interface_agent_prompt_2026-12-15.md`. Everything in that prompt still applies (FROZEN_MODEL rules, evidence labels, no validation by fitting, pre-registration). This addendum records what the last hardware results do to the model and what to do next. Verify every statement below against `research/evidence/hw_observations.json` and the docs before relying on it.

## 1. New calibration rows (add to §4 of the original prompt)

| # | Image | Observation | Notes |
|---|---|---|---|
| 11 | `e6c58c13…` (np9 slot flow "restored") | **No gameplay result recorded.** The chip was later overwritten with `1dd2cd8b`. | Treat as UNTESTED. |
| 12 | `1dd2cd8b…` stock-like layout (slot/params `$08C0–$08CF`, blobs `$0900`, page 3 cleared, no `$0F` use) | every row launches Alien 3; game sound works | HW-OBSERVED fail |
| 13 | `7ef60b17…` low-RAM layout (slot `$03FE`, params `$03F0`, blobs `$0300`, page 3 preserved; shims/state still `$0800–$08BF` / `$0A20–$0EFF`) | built, **not flashed** | pre-register predictions (§4) |

## 2. What this falsifies in the agent's current model

1. **`page0f_alias_07` is falsified.** The "stock-like" image `1dd2cd8b` never touches page `$0F`. The model predicted it would launch correctly (launch identity 37/37 and 29/29 under that profile) and the board did not. Remove its label "candidate oracle profile" and its "explains d79 + np9 + stock" claim from `docs/cvt_memory_flash_model_2026-12-15.md`; it was fitted to the d79 failure and failed its first held-out prediction.
2. **The new gate uses a profile the docs call refuted.** `launch_slot_alias_gate.py` and the commit message use `--ram-2k` (`mirror2k`) to "reproduce" the 1dd2cd8b failure. The same doc marks `mirror2k` "REFUTED by np_launch9 T1 hardware pass". Either the np9 T1 decode is wrong (it was decoded from audio RMS and the findings doc says "most likely probe result"), or `mirror2k` is a coincidental reproduction of a different cause. This contradiction must be resolved explicitly, not carried silently into a gate.
3. **"np9 slot flow restored" is not exact.** `docs/np11_restore_np9_slotflow_2026-12-15.md` tabulates np9 with "high RAM: not cleared", but its fix list (step 4) clears `$0F00–$0FFF`. If that is right, `e6c58c13` was never the np9 flow, and a 1 KiB mirror (`$0Fxx ≡ $03xx`) is not excluded by np9. Re-derive np9's actual loader bytes (disassemble the `fefcfd0b` loader from `$E7E000`) and fix whichever doc is wrong.

## 3. Task A — reconcile, do not fit

Build the hypothesis × observation matrix from WP2 of the original prompt, now with these rows as the held-out test set. At minimum:

| Observation | `full4k` | `mirror2k` | `mirror1k` | `page0f_alias_07` | open/unreliable upper RAM |
|---|---|---|---|---|---|
| stock 240/240 | must pass (else refuted) | | | | |
| np9 T1 pass | | | | | |
| np9 NROM/MMC3 rows launch | | | | | |
| np9 shim rows fail | | | | | |
| d79e78bf all-Alien | | | | | |
| 1dd2cd8b all-Alien | | | | | |

Fill each cell by running cvt (not by reasoning). If **no** variant is consistent with every row, say so: it means a mechanism is missing, or one observation (probably the T1 decode) is wrong, or the cause is not RAM at all. In that case also list the non-RAM explanations that fit the same rows, in particular:
- every failing np11 image shares new library records/descriptors/titles that np9 does not have, so a **data-side** cause (descriptor byte 7 read as 0, record/descriptor placement, a sector that reads differently at console speed than at the programmer's) fits d79, 1dd2cd8b, bed3a20c and dd40e286 equally well;
- `e6c58c13`, the only image that isolates "np9 loader + new data", has no result.

Never write "explains" for a profile unless it also predicted a result it was not fitted to.

## 4. Pre-registered predictions for `7ef60b17` (commit before the hardware result)

Fill in from cvt under each surviving variant. My own expectations, to check against the model:
- If upper RAM misbehaves as a mirror/alias (any variant): own-title launch for NROM/MMC3-class rows as in np9; shim rows (MMC1, CNROM, VRC, UxROM, Mega Man) **still fail**, because shim code and state are still at `$0800+` (the agent's own record: 20/37 rows reach their own reset and 9 shim faults under `--ram-2k`); P1/P2 T1 fails.
- If every row again launches Alien 3: the slot-path-through-upper-RAM story is wrong for the launch failure. The cause is then on the data side or in flash reads, and the RAM hypotheses should be shelved until a probe shows otherwise.

## 5. Task B — design to the proven envelope, not to a guessed profile

While the mechanism is undetermined, make the image pass under **every** profile that is not refuted, rather than picking one:
- Keep slot, parameters, launch blobs, shim code and shim state inside `$0000–$07FF` (stock-proven: 2048 addresses; np9 proves the `$0300` blob and `$03FE` slot). The shims currently occupy `$0800–$0EFF`. Relocate them into `$0400–$07FF` (and the page-2 free bytes if needed); each row copies only its own shim, so size per mapper is what counts. Report the byte budget per mapper before changing anything.
- Acceptance for the next image: launch identity 37/37 and the 29-title survey 29/29 with 0 faults under **both** the default model and `--ram-2k`, plus `mirror1k`. Today it is 20/37 with 9 shim faults under `--ram-2k`; that number is the target to drive to 29/29.
- Probes that deliberately write `$0800/$0FFF` stay in a probe row only; they must not be on the path of any game row.
- Use the footprint check from WP1 to prove the image touches nothing above `$07FF` on any game row.

## 6. Task C — make the next flash discriminating

One flash should settle "is the slot lost after the clears, or never copied?". Add two beacons to the diagnostic loader, using the existing beacon/tone mechanism (the bed3a20c recordings show it works on the board):
- B1: immediately after `LDA $0207`, before any clear: one tone if `$0207 == 0`, two tones otherwise.
- B2: just before the dispatch, after all clears: one tone if the slot byte read at dispatch is 0, two otherwise.
Add a decoder note for the four outcomes (B1/B2 = 2/2 healthy; 1/1 data side or menu copy gives 0; 2/1 slot lost in the clears — RAM story). Keep the existing loader beacons distinguishable from these.

## 7. Reporting

Same three sections as the original prompt (Established / Consistent-with / Undetermined). In the final report state which of the five rows in §3 each variant fails, and state plainly whether any variant explains every row.
