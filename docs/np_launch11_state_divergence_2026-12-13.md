# np_launch11 state divergence status (2026-12-13, probe-fixes build)

The probe-fixes build does not change any game payload or shim behaviour, so
the cvt-vs-FCEUX state divergences are unchanged. No new FCEUX frame
comparison was run for this build; the entries below state whether the
existing evidence explains the divergence or leaves it open.

| title | mapper | status | reason / label |
|---|---|---|---|
| MEGA MAN | 2 UxROM | EXPLAINED (timing) | UxROM shim JSRs inside NMI; frames match within one frame (2.1 at one frame). CVT-MEASURED |
| METROID | 1 MMC1 | EXPLAINED (timing) | MMC1 apply cost in NMI; frame digests match the reference. CVT-MEASURED |
| PUNCH OUT | 9 MMC2 (no shim) | OPEN | MMC2 shim is no longer packed; payload runs, but state divergence has no proven cause. UNDETERMINED |
| BATTLE CHESS | 1 MMC1 + CHR-RAM | OPEN | CHR-RAM upload/timing; colour and state differences not separated. UNDETERMINED |
| CPTN TUBASA | 23 VRC | OPEN | VRC aperture timing; Contra-style NMI budget not measured per title. UNDETERMINED |
| INDIANA JONES | 2 UxROM | OPEN | UxROM X/Y JSR migration is in place; remaining divergence not localised. UNDETERMINED |
| NINJA GAIDEN | 1 MMC1 | OPEN | no per-title cause recorded. UNDETERMINED |
| DRAGON WARRIOR | 2 UxROM | OPEN | frames matched in the earlier survey; state divergence remains. INFERENCE (timing) |

Frame comparison with a reference (the earlier P0 item) is **closed for the
six working titles** and for the frame digests listed in
`docs/np_launch11_preflash_signoff_2026-12-13.md`; it is **open** for the
eight rows above. Closing them needs the same in-level FCEUX comparison at
the declared capture frames, per title, with the divergence point isolated.

Labels: EXPLAINED = a concrete mechanism plus matching frames; OPEN = no
proven mechanism; UNDETERMINED = evidence missing.
