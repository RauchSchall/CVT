# Whole-image np_launch9 ↔ np_launch11 diff (2026-12-16)

Task C / §1.6 asks for a **whole-image** diff, because the earlier
`docs/np11_slot0_bytediff_2026-12-14.md` covered only `$060000-$080000`.
Compared:

- `custom_rom/np_launch9.bin`
  `fefcfd0be30dbae1591434ad46d0d8a69b8e51b67046e9eb4b36914d57f78c4b`
- `custom_rom/np_launch11.bin` (2026-12-16 diagnostic candidate)
  `95197d62ec444fde97986d7b86da4939cf6bc1c493ae84192e16517c4404d166`

Full machine-readable result, including all 1052 changed physical ranges:
`research/evidence/np9_np11_whole_image_diff_2026-12-16.json`.

## Whole-image result (16 MiB = 16,777,216 bytes)

**31,270 bytes differ** (0.19% of the image) in 1,052 contiguous ranges.

| physical category | ranges | bytes |
|---|---:|---:|
| menu data `$060000-$06CFFF` (records, title pool, descriptors, old unused diagnostic title area) | 25 | 516 |
| payload/copies (mapper fixes, title-specific patches, relocated Bomberman copies) | 697 | 24,043 |
| template page `$E00000` (new low-RAM template blobs) | 160 | 2,686 |
| signature at `$E7C800` | 1 | 16 |
| loader page `$E7E000-$E7FFFF` (main code, probes/T2, beacons, template descriptors) | 169 | 4,009 |

## Library rows 0–28: what is identical (confirmed)

| check | result |
|---|---|
| menu code/art physical `$060000-$0682AF` | **0 diffs** |
| menu code/art `$06D000-$07D000` | **0 diffs** |
| menu code/art `$07E000-$07E9A4` | **0 diffs** |
| stock launch stub `$07E9A4-$07EA94` | **0 diffs** |
| menu code/art `$07EA94-$07F000` | **0 diffs** |
| library descriptors (records 0–28, 12 bytes each) | **0 diffs** |
| loader dispatch tables `$E840-$E8BF` | **0 diffs** |
| loader per-game config routines, library slots 0–28 (`$E8C0-$F1FF`) | **0 diffs** |

The only menu-data changes touching rows 0–28 are **title pointers** for 11
library rows whose display titles were shortened or prefixed for CHR-RAM
(`$0682B7...` etc; the 318-byte title pool at `$068900`), not descriptors,
gids, or launch routines.

Diagnostic descriptors changed only slot byte 7 for gids `272-275`
(records 31/32/34/35: the reordered diagnostic rows), as expected. The old
np9 diagnostic title strings at `$06B000` are outside the menu text window
and are no longer used.

## Consequence for the "new descriptors" hypothesis

The earlier claim is confirmed on the whole image: for rows 0–28 the menu
code, stock stub, descriptors, dispatch tables, and per-game config routines
are byte-identical to np9. Those rows also went to Alien 3 on hardware with
`d79e78bf` and `1dd2cd8b`. A data-side explanation cannot be a new descriptor
or new menu code for rows 0–28; it would have to be a record/title-pointer or
flash-read difference, while the row-0–28 failures do not distinguish it from
the RAM/loader hypotheses. The next diagnostic image's B1/B4/B5 beeps are
designed to separate those causes.
