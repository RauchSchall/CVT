# NP final test sheet (one page; record order 0-25)

Base image: `custom_rom/np_final_castlevania.bin` (26 rows, snapshot CHR)
sha256 `9d158b3672eda24a9ddcb4740481b664c1483edbde038aab0d002e140325bccd`.
On-board image: `custom_rom/bin/tobi.bin` (boot-screen variant of the base,
26 rows, snapshot CHR)
sha256 `46fb31297129d853e4be8edb56fc06adf57e30787e77ebfe79b0285ce83b26cd`.
Preflight gates say GO (`flash_candidate: true`). The base was successfully
flashed and a full Pi readback matched `9d158b36…` exactly. On 2026-12-20
`marius.bin` (`bd2db04c…`), `jens.bin` (`8861a759…`), and `tobi.bin`
(`46fb3129…`, on the replacement Macronix MX29GL128E) were flashed, each with
two independent full Pi readbacks matching exactly; **on-board contents are
now `tobi.bin`**.
Flashing/readback is not gameplay verification: no board gameplay observation
has been recorded for these images yet (the six T0 rows have prior board
evidence with the shared gameplay bytes; T1/T2/T3 rows remain unproven).
Boot-screen variant `tobi.bin` passes the same gates and is full-readback
verified but is **not hardware-verified** (no board gameplay observation).
`custom_rom/np_final_dynamic.bin` is an old comparison image and is **NOT A
FLASH CANDIDATE** (never flash it or `custom_rom/bin/marie.bin`).

Play each row; tick Pass/Fail and note the failure code:
**B** black/blank, **G** garbled/wrong tiles, **N** no sound, **R** returns to menu, **H** hangs.
Tier meaning: **T0** bytes proven working on board; **T1** proven mechanism, new title/ROM; **T2** unproven mechanism/cave; **T3** CHR-RAM packed snapshot (scene-limited).

| # | Tier | Row title | Pass looks like | Fail code / note |
|---:|---|---|---|---|
| 0 | T0 | ALIEN 3 | title + playable level, sound | | |
| 1 | T0 | BATMAN | title + playable level, sound | | |
| 2 | T0 | BOMBERMAN | title + playable stage, sound | | |
| 3 | T1 | CPTN TUBASA | title + playable match (formation/stats phase may differ from FCEUX) | | |
| 4 | T2 | CASTLEVANIA | title + first level visible (bank-converted title/gameplay CHR sets; other scenes unverified) | | |
| 5 | T2 | CHESSMASTER | title/board visible (MMC1 CHR-ROM shim; reset RMWs NOPed) | | |
| 6 | T1 | CHIP N DALE | title + playable level, sound (native MMC3 swap) | | |
| 7 | T1 | PINBALL QUEST | title/menu + playable table, sound (native MMC3 swap) | | |
| 8 | T1 | EXCITEBIKE | title + playable track, sound | | |
| 9 | T1 | HE-MAN | title/player-select + playable level, sound | | |
| 10 | T1 | LODE RUNNER | title + playable stage, sound | | |
| 11 | T1 | MEGA MAN | Remastered title/stage select + playable level (Cut Man clean; native MMC3 CHR-ROM, no shim) | | |
| 12 | T3 | METROID | title/password/gameplay visible; CHR-RAM packed snapshot (scene/colour-limited, expected snapshot) | | |
| 13 | T2 | MIGHTY FINAL FIGHT | title + playable level; HUD fixed in cvt; new `$FD7C` latch/reload cave unproven on board | | |
| 14 | T0 | NIGHTSHADE | title + playable level, sound | | |
| 15 | T1 | NINJA GAIDEN | title + playable stage, sound (native MMC3 IPS; original reset `INC $FFDA` RMW is pinned/benign) | | |
| 16 | T1 | PUNCH OUT | title + playable round (timer/pose/title state may differ from FCEUX, coherent) | | |
| 17 | T1 | RAMPAGE | title + playable level, sound | | |
| 18 | T1 | RVRCTYRANSOM | title + playable street, sound | | |
| 19 | T0 | SOLAR WARS | title + playable level, sound (known working baseline) | | |
| 20 | T0 | SUPERMARIO 1 | title + playable 1-1, sound | | |
| 21 | T2 | SUPERMARIO 3 | title + playable map/stage, sound (split/status `$E262` cave not board-seen; cvt status bar fixed) | | |
| 22 | T1 | TETRIS | title + playable block screen, music (native MMC3 swap) | | |
| 23 | T1 | FRACTAL | two-colour Mandelbrot (NROM CHR-ROM, self-initialising; new ROM, cvt-only) | | |
| 24 | T3 | BAD APPLE | static tile snapshot + nametable animation (CHR-RAM packed snapshot, scene-limited) | | |
| 25 | T1 | HACK.PNG | hack.png image in four NES greys (NROM static viewer; menu title dot renders as a space; new ROM, cvt-only) | | |

Current sweep (2026-12-19, `9d158b36`): cvt 26/26 `menu_ok`, no fault; FCEUX
comparison at frames 250/500/900/1400/2200/3200/3500 shows no garble at the
tested frames and Mega Man Remastered is PASS (`max_mean 1.61`, worst frame
2200); the 8 no-reference rows (Pinball Quest, Metroid, Tetris, Chip n Dale,
Ninja Gaiden, Bad Apple, HACK.PNG, FRACTAL) render coherently in cvt. These
are emulator/model results for T1/T2/T3, not hardware proof. See
`docs/np_final_review_2026-12-19.md` §5-§6 for details.

Hardware check rule: play T0 rows first, then T1/T2/T3 rows; record every
board outcome in `research/evidence/hw_observations.json` with `source=user`
and the on-board image's SHA-256 (`46fb3129…` for `tobi.bin`, `8861a759…` for
`jens.bin`, `bd2db04c…` for `marius.bin`, or `9d158b36…` if the base is
reflashed). Never infer a board result. Historical local cvt check
(2026-12-19): on the earlier `np_final.bin` `2c056961` candidate the user
confirmed row 20 NIGHTSHADE in cvt; logged in
`research/evidence/cvt_user_observations.json`, not a hardware result.
