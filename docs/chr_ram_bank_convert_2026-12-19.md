# CHR-RAM -> banked CHR-ROM conversion (2026-12-19; historical note)

> **Current status (2026-12-19):** this file records the early 29-row scan
> and decision, now superseded for the release. The current image is
> `custom_rom/np_final_castlevania.bin`
> (sha256 `9d158b3672eda24a9ddcb4740481b664c1483edbde038aab0d002e140325bccd`,
> 26 rows). Mega Man is now a native MMC3 CHR-ROM **Mega Man Remastered**
> ROM (USA base + `mmRfix` IPS, 256 KiB PRG + 256 KiB CHR, slot 16, no
> UxROM shim or CHR selector; T1), not a bank-converted CHR-RAM conversion.
> Maniac Mansion and Bionic Commando are removed from the menu. Only Metroid
> and Bad Apple remain CHR-RAM packed snapshots (T3); Castlevania remains
> the bank-converted T2 row; FRACTAL and HACK.PNG are native NROM
> CHR-ROM/static rows. See `docs/np_final_review_2026-12-19.md` and
> `docs/np_final_recipes_2026-12-17.md`.

Hardware truth: no external SRAM; only 4 KiB program + 2 KiB video RAM
(`docs/HARDWARE_FACTS.md`). CHR-RAM titles cannot upload tiles. The only
hardware-compatible fix is to bake each tileset into flash and select it with
the video-bank registers (the path CHR-ROM titles use). This is per-title work.

## Historical scan (earlier 29-row image)

Scan (`tools/custom_nes/chr_scan.py`, writable-CHR run) and fixed-bank free
space (last 16 KiB of PRG):

| record | title | distinct sets | CHR-write frames | fixed-bank free | safe ROM selector? |
|---:|---|---:|---:|---|---|
| 6 | Castlevania | 4 | 26 | 39 B of $00 (referenced) | **done** (low-RAM selector at `$07CF`) |
| 16 | Mega Man | 4 | 14 | 181 B | **yes** (superseded: native MMC3 Remastered) |
| 18 | Metroid | 3 | 9 | <16 B | no |
| 15 | Maniac Mansion | 8 | 198 | 369 B | **yes** (removed from menu) |
| 3 | Bionic Commando | 11 | 232 | 76 B | **yes** (removed from menu) |
| 17 | Metal Gear | 6 | 125 | <16 B | no |
| 13 | Indiana Jones | 9 | 895 | <16 B | no (also continuous CHR writes) |
| 2 | Battle Chess | 6 | 100 | 16 B | no |

The earlier decision (convert Mega Man, Maniac, Bionic) is superseded by the
current 26-row release: Mega Man uses the native MMC3 Remastered ROM and the
other two titles are removed.

## Method (per title)

1. Bake the distinct 8 KiB tilesets into flash at separate video windows.
2. The video window base comes from `$4100` low nibble, `$2018` D6-D4, and the
   `$2012-$2017` CHR banks (loader writes `$2016=base`, `$2017=base+2`,
   `$2012..$2015=base+4..7`).
3. Replace the CHR copier's 3-byte `STA $2007` with `JSR <selector>`; the
   selector runs on the first byte of a chunk (`$0C|$0D==0`), chooses the
   window from the upload source pointer (`$00/$01`), then does the original
   `STA $2007` and `RTS`. Selector lives in the title's fixed-bank free run.
4. Verify in cvt (snapshot mode) at title vs gameplay before it is a candidate.

## Castlevania result (current release)

`build_np_final.py --castlevania-chr` writes the 26-row
`custom_rom/np_final_castlevania.bin` (`9d158b36…`). It bakes the title set at
window 0 and the gameplay set at window 6 (`$2018.D6-4`), patches the CHR
copier `STA $2007` at CPU `$FDA2` to `JSR $07CF`, and uses the 31-byte
selector to set `$2018` on the first byte of a chunk keyed on the source high
byte (`$9F` gameplay, `$B1` title). It remains **T2** with a UxROM shim at ROM
`$FF2A`; only the title and gameplay sets are baked, so other scenes are
unverified. The current FCEUX/cvt sweep is WARN but coherent for the tested
frames (`docs/np_final_review_2026-12-19.md` §6); it has not been observed on
the board.

Historical note: the earlier 29-row experiment (`14893a77…`, before the
current removals/Mega Man change) recorded cvt title/gameplay means
0.65/0.22 and 0.00/0.15, verifier PASS, and launch identity 29/29. Those
results are historical and do not describe the current 26-row image.
