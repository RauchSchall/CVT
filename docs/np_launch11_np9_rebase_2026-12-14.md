# np_launch11: all-Alien hardware observation and np_launch9 re-base (2026-12-14)

## Hardware observation

`bed3a20c…` (menu3, 9/9) was flashed and verified twice, then run after a
solder repair. **Every row still launched Alien 3**, including
`BOARD PROBE MEM` and `BOARD PROBE SHIM`. The recordings contain Alien game
audio, not the probe sequence. The Bomberman clip contains the three loader
beacons; see `docs/np11_t4_t5_validation_2026-12-14.md` for the T4 update.

## What cvt shows (and does not show)

cvt trace at launch (Contra, record 9):

```text
LW 9844092 0207 00 E82E   ; screen/stub write
LW 9851941 0207 09 E8F4   ; descriptor copy loop
```

The menu's launch code is at `$E86F-$E93F`:

```text
E8E5 LDY #0
E8E7 LDA ($62),Y   ; pointer low
E8E9 STA $66
E8EB INY
E8EC LDA ($62),Y   ; pointer high
E8EE STA $67
E8F0 LDY #0
E8F2 LDA ($66),Y
E8F4 STA $0200,Y   ; copy 8-byte descriptor to $0200-$0207
E8F7 INY
E8F8 CPY #8
E8FA BCC $E8F2
```

In cvt, byte 7 of the copied descriptor is the loader slot (`$0207 = 9`
for Contra). **cvt does not reproduce the hardware failure**: `dd40e286`
(8/8, hardware all-Alien) passes the launch-identity gate 37/37. The cause
of the silicon `$0207 = 0` (or the later Alien launch) is **UNDETERMINED**;
the `LIST_ROW/LIST_COL` 8/8 → 9/9 change did not fix it, and the earlier
8/8 cause claim is withdrawn. See:

- `docs/np11_slot0_dataflow_2026-12-14.md`
- `docs/np11_slot0_bytediff_2026-12-14.md`
- `docs/np11_slot0_cvt_regression_2026-12-14.md`
- `docs/np11_slot0_regression_agent_prompt_2026-12-14.md`

The P1/P2 beep check is also open: the P1/P2 recordings do not show the
three-beep loader sequence (only a single ~219 Hz blip), which if confirmed
would mean slot 35/36 reached the loader rather than slot 0. The probe-row
beep status is recorded as UNDETERMINED in `hw_observations.json`.

## Re-based candidate

The current candidate uses **np_launch9's menu/launch chain**
(hardware-proven title mapping on silicon) and applies the current loader,
probes, mapper fixes and short titles:

```text
custom_rom/np_launch11.bin
d79e78bfde2edcdf1dd9b7c5d63ebb5625f5dbd315c6d548de3ac325041f39d2
release: bb7640be423709b804455cf7cabc7140c93612fa82159cd71aab597a423e1b12
```

The chip currently holds `c0b60679…` (flashed, two dumps matched); the only
difference is the corrected T4 expected table (A9 window mapping; T4 now
passes 16/16 in cvt).

Gates:

| gate | result |
|---|---|
| independent verifier | PASS (37 rows) |
| preflash_check | PASS |
| hw_contract | VERDICT PASS |
| launch identity | 37/37 (diagnostic and release) |
| launch contract gate | PASS (fails dd40/bed3a20c, passes np9/current) |
| 29 custom titles | 29, 0 faults |
| rebuild | byte-identical |

The menu art is the older np_launch9 menu, not menu3. Re-basing is a
fallback that avoids the menu3 path whose hardware failure cvt does not
model; it is not a claim that the menu3 cause is known. The menu3 screen
can be transplanted later after the hardware launch result.

## What to test

Flash `d79e78bf…` (or test the already-flashed `c0b60679…`, which has the
same launch chain), then press START on a few non-Alien rows (Batman,
Contra GS, Metroid, Tetris, SMB3). If they launch their own titles, the
launch mapping is fixed and the probes can be decoded. Three loader beeps
are present on library/diagnostic rows; P1/P2 skip them.
