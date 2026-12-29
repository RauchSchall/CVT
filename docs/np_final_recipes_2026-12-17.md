# NP final stock recipes, static checks and flash checklist (2026-12-17; updated 2026-12-19)

> **HARDWARE FACT (2026-12-19):** there is **no external SRAM**; only a 4 KiB on-chip program RAM + 2 KiB video RAM. `$6000–$7FFF` is unavailable in 16-bit flash mode (A9 p.28). See `docs/HARDWARE_FACTS.md`. In the current 26-row menu, only `METROID` and `BAD APPLE` are CHR-RAM packed-snapshot rows (VRWB=0, IVRCH off, T3). `CASTLEVANIA` uses bank-converted title/gameplay CHR sets + a UxROM shim in ROM (T2); `MEGA MAN` is now a native MMC3 CHR-ROM Remastered ROM (T1), not a CHR-RAM title. The removed CHR-RAM/old titles (Battle Chess, Bionic Commando, Metal Gear, Indiana Jones, Maniac Mansion, Dragon Warrior, Contra GS) are not in the menu.

Evidence labels: **IMAGE-PROVEN** (read from `QSS_RetroGamer_stock_rom.bin`), **CVT-MEASURED**, **A9-PRINTED**, **HW-OBSERVED**, **INFERENCE**.

## Current release image, build and gates (2026-12-19)

Image: `custom_rom/np_final_castlevania.bin` (16 MiB, 26 rows, snapshot CHR)
sha256 `9d158b3672eda24a9ddcb4740481b664c1483edbde038aab0d002e140325bccd`

Menu order (records 0-25):

`ALIEN 3, BATMAN, BOMBERMAN, CPTN TUBASA, CASTLEVANIA, CHESSMASTER,
CHIP N DALE, PINBALL QUEST, EXCITEBIKE, HE-MAN, LODE RUNNER, MEGA MAN,
METROID, MIGHTY FINAL FIGHT, NIGHTSHADE, NINJA GAIDEN, PUNCH OUT, RAMPAGE,
RVRCTYRANSOM, SOLAR WARS, SUPERMARIO 1, SUPERMARIO 3, TETRIS, FRACTAL,
BAD APPLE, HACK.PNG`

Build inputs and commands:

- `custom_rom/np_launch6_menu3art.bin` (art-only menu3 base; never use the
  full `np_launch6_menu3.bin`, which repeats the forbidden menu3 code patches
  and fails `launch_contract_gate`).
- `custom_rom/np_launch11.bin` loader page bytes, `custom_rom/work/catalog.json`,
  `tools/custom_nes/build_np_final.py`, `final_shims.py`, `build_launch_matrix.py`.
- Mega Man: `custom_rom/Mega Man (USA).zip` + `custom_rom/mmRfix.zip` →
  `custom_rom/work/megaman_mmc3/remastered_mmc3_usa.nes` (256K PRG + 256K CHR,
  sha256 `ee56cacab805218f41f3d9fb68160502909ed4d90f85b675ebdd53f0b4dee9bd`).

```bash
python3 tools/custom_nes/build_megaman_mmc3.py        # prerequisite Remastered MMC3 ROM
python3 tools/custom_nes/build_np_final.py --castlevania-chr  # writes np_final_castlevania.bin
sha256sum custom_rom/np_final_castlevania.bin
```

Reproduction is byte-identical: `build_megaman_mmc3.py` reproduces
`ee56cac…` and `build_np_final.py --castlevania-chr` reproduces
`9d158b36…`.

Current gate results on `9d158b36`:

```bash
python3 tools/custom_nes/verify_bin_independent.py custom_rom/np_final_castlevania.bin
python3 tools/custom_nes/launch_identity_gate.py --rom custom_rom/np_final_castlevania.bin
python3 tools/custom_nes/launch_contract_gate.py --rom custom_rom/np_final_castlevania.bin
python3 tools/custom_nes/launch_slot_alias_gate.py --image custom_rom/np_final_castlevania.bin
python3 tools/bench/preflash_gate.py custom_rom/np_final_castlevania.bin \
  --skip-stock-fills --jobs 8 \
  --out-json custom_rom/np_final_castlevania.preflight.json
ctest --test-dir cvt/build -j 4 --output-on-failure
```

- `verify_bin_independent.py`: **PASS (26 rows)**.
- `launch_identity_gate.py`: **26/26**.
- `launch_contract_gate.py`: **PASS** (art-only menu3 base).
- `launch_slot_alias_gate.py`: **26/26 full4k + 26/26 mirror2k**.
- `ctest`: **35/35**, including `cvt_strict_digest` (stock 240/240 and strict
  digest `1d5ee0d12a06573f71ea4f32ef7fc2270588d3923fbaf9c9a8a5383519bb48c3`
  unchanged).
- `preflash_gate.py`: **GO** (`verdict GO`, `flash_candidate true`,
  `chr_mode snapshot`); **18 GO / 550 RISK**, all RISKs labeled `UNPROVEN`
  and no hard NO-GO; envelope, launch identity and candidate fills **26/26**
  under both `full4k` and the blocking `mirror2k+G4` profile (14 fill/variant
  runs all 26/26). Stock fills are skipped (`stock_fills {}`); stock is
  verified separately by CTest. Per-gid hard `FLASH-WRITE` pins allow only
  mapper-register addresses with FWEN=0 plus Ninja Gaiden's exact pinned
  `$FFDA:$EF:…:0` original reset RMW (`INC $FFDA`, ignored ROM-space RMW,
  unchanged from original/IPS ROM).

Emulator sweep (2026-12-19, `9d158b36`): cvt 26/26 `menu_ok`, no fault; FCEUX
comparison at frames 250/500/900/1400/2200/3200/3500 shows no garble at the
tested frames. Mega Man Remastered **PASS** (`max_mean 1.61`,
`max_changed 0.0167`, worst frame 2200). 7 rows PASS, 9 WARN (coherent
state/timing/palette), 2 STATE_DIVERGENCE (Punch Out, Cptn Tubasa; coherent
screens), 8 NO_REFERENCE visually coherent in cvt (Pinball Quest, Metroid,
Tetris, Chip n Dale, Ninja Gaiden, Bad Apple, HACK.PNG, FRACTAL). Full
numbers are in `docs/np_final_review_2026-12-19.md` §6. This is emulator/model
evidence, not hardware proof for T1/T2/T3 rows.

## Dynamic-CHR comparison images (never flash)

`custom_rom/np_final_dynamic.bin` is an old 29-row dynamic-CHR comparison
image (sha256 `2a7e853a06cbc2eab44a5b892d0d8affaff6d2285e1cac92afec46781779cf50`,
layout `chr_mode=dynamic`). It is not the release and must never be flashed;
its preflight report is NO-GO with `flash_candidate: false` and
`note_flash_candidate: "COMPARISON IMAGE, NOT A FLASH CANDIDATE"`.
`custom_rom/bin/marie.bin` is also a dynamic comparison image, not a
candidate. `preflash_gate.py` stamps any dynamic-CHR image NOT A FLASH
CANDIDATE and never sets `flash_candidate: true`, even with
`--allow-dynamic-chr` (diagnostic runs only).

## Current per-row tiers (sum 26)

| tier | count | rows |
|---|---:|---|
| **T0** (board-proven with these bytes) | 6 | Alien 3, Batman, Bomberman, Solar Wars, Super Mario 1, Nightshade |
| **T1** (proven mechanism, new title/ROM) | 14 | Cptn Tubasa, Chip n Dale, Pinball Quest, Excitebike, He-Man, Lode Runner, Ninja Gaiden, Punch Out, Rampage, River City Ransom, Tetris, FRACTAL, HACK.PNG, Mega Man |
| **T2** (unproven mechanism/new cave) | 4 | Castlevania, Chessmaster, Mighty Final Fight, Super Mario 3 |
| **T3** (CHR-RAM packed snapshot) | 2 | Metroid, Bad Apple |

Gates never upgrade a tier. Only the T0 rows have hardware observations with
these bytes; base `9d158b36` was flashed and full-readback verified, and
boot-screen variants `marius.bin` (`bd2db04c…`), `jens.bin` (`8861a759…`),
and `tobi.bin` (`46fb3129…`, on the replacement Macronix MX29GL128E) were
flashed on 2026-12-20 with two matching full Pi readbacks each; the board
currently carries `tobi.bin`. No board gameplay observation exists for these
images yet.

Byte-diff note: the tracked `custom_rom/np_final.diff.json` describes the
earlier 29-row `np_final.bin` (`2c056961…`; 42,050 bytes / 1,847 ranges vs
`np_launch11.bin`), not this image. A raw byte comparison of current
`np_final_castlevania.bin` against `np_launch11.bin` (`95197d62…`) differs in
1,158,702 bytes across 39,066 ranges (includes the replaced native MMC3
ROMs/Mega Man Remastered and menu/removal changes); no categorized diff
sidecar has been regenerated for `9d158b36`.

## 1. Stock 240-in-1 recipes

The stock payloads are pre-converted binaries (`research/evidence/original_240_conversion/README.md`); no original-mapper field exists in the repo metadata. The actual hardware-proven write styles in the stock are:

- **Legacy `$8000/$8001` aperture (most titles, ~162/235 write a mapper port):** e.g. CHAMPION BOAT `$C42A STA $8000`, `$C430 STA $8001` (forwarded `$4105/$4107`), CURLY MONKEY `$C42A`/`$FD30`, ENCHANTER `$C42A`/`$F1A9`, DRAGON-style `$E000/$C000` timer writes. This is the stock MMC3-style path; direct `$8000/$8001` pairs are not atomic against NMI because `$8000` even changes `$4105` (index).
- **Direct single-store VT18 writes (28 stock titles contain them):**
  - CHR windows `$2012-$2017`: e.g. SHARK `$F24B STA $2016`, `$F250 STA $2017`, `$F32D/$F332` bank updates; AMUSEMENT PARK2 `$D309/$D30E/$D313/$D318` (`$2012-$2015` = 04..07) and `$D260..$D29B` (08..0F); FATEFUL BATTLE `$8BE7..$8BF6` (00..03), `$A272..$A281` (04..07), `$86FC..$8711` (0C..0F); JUMPING WEALD `$8B76..$8B85`, `$A615..$A624`; PONG PONG `$F0E6..$F0F5`, `$AC31..$AC40`; PUPPET SHOW `$F239..$F248`, `$F16C..$F17B`.
  - PRG/control: LAWN PURGE `$6FA6 STA $4107`, `$6FBF STA $4108`, `$6F76 STA $4109`, `$6F2C STA $410B`, `$702E-$7052` direct CHR stores; SQOON `$FFCE STA $4106`, `$FFD9 STA $4107`, `$FFDE STA $4108`; FRUIT BOXES `$1DC0 STA $4100`, `$1DC5 STA $2018`, `$1DCF STA $410B`, `$1DD4..$1DE3 STA $410A`, `$1DCA STA $201A`.
  - Stock direct titles write `$4106` only as `0` (SQOON); **no stock title uses one-page `$4106.D1`** (A9 p.27 is the source for D1=1).
- **CHR supply:** stock never sets `$2018` VRWB nonzero (`$2018` values 00..70 low bits 0) and never sets `$4105.D5` (`$4105` 0..7), so the stock has **no CHR-RAM runtime upload recipe**. All stock video is read-only flash selected by `$2012-$2017/$2018.$4100`; no CHR-RAM-origin stock title is proven. Custom CHR-RAM rows are therefore flash snapshots (T3), not writable-window rows.
- **VRC-like / MMC1 serial / CNROM:** no stock title exercises VRC2b; no stock payload contains MMC1's 5-bit serial protocol or a CNROM single-bank-write patched into a serial chain. The stock does prove direct single stores and the aperture path (MMC3-style), not the old custom "single-write MMC1 collapse".

## 2. Static checks on shim titles (2026-12-17 historical reference)

These measurements were made on the then-29-row test image; removed titles are
not in the current 26-row menu. Current reachable shims: Castlevania (slot 6:
`$07CF` selector and ROM UxROM block at `$FF2A`), Chessmaster (slot 7: MMC1
shim at `$0200`), Solar Wars (slot 25: CNROM shim at `$00B0-$0100`). Native
MMC3 swapped rows (Chip n Dale slot 8, Pinball Quest slot 9, Metroid slot 18,
Mega Man slot 16, Tetris slot 28) carry no shim; dead removed slots
3/10/13/15/17 retain inert old blocks at `$7F00/$7A00/$6200`.

1. **MMC1 control values written (instrumented CVT run, 1200 frames):**

   | title (old slot) | MMC1 control values | meaning |
   |---|---|---|
   | BATTLE CHESS (2), BIONIC COMMANDO (3), MANIAC MANSION (15), METROID (18) | `0x0E`, `0x0C` | PRG mode 3, 8K CHR, mirroring 0/2 |
   | CHESSMASTER (7) | `0x0C`, `0x1F` | PRG mode 3, 8K/4K CHR, mirroring 0/3 |
   | CHIP N DALE 2 (8), DRAGON WARRIOR (10) | `0x1E` | PRG mode 3, 4K CHR, mirroring 2 |
   | TETRIS (28) | `0x10` | **PRG mode 0** (32K bank), 4K CHR, **one-screen lower mirroring (0)** |

   Fix: mirroring bits 0/1 now write `$4106` directly with `D1=1` (`02/03`), modes 2/3 write `00/01`; CHR register writes now use real `REG1/REG2` mapping; Tetris PRG mode 0 is representable for its single 32K bank (REG3=0 observed); no MMC1 title uses mode 1/2.
   **Contra `$9000` mirroring:** the sole site (`$1FB38 LDA #0; STA $9000` in the fixed bank) was inside the CHR flush region replaced by the builder with `JSR vrc_update; LDA #0; STA $4106; RTS` (see historical layout slot 9). Contra GS is no longer in the menu (replaced by Pinball Quest).

2. **Leaks outside shim helpers (`$8000+` writes that forward to `$4101-$4106`; CVT footprint, 1200 frames):** on the historical image, unpatched writes were BIONIC reset `$FFE1 INC $FFE1` → `$4104`; CHIP N DALE 2 reset `$FFE1 INC $FFE1` → `$4104`; CHESSMASTER reset `$FFEB..` `INC $9FFF/$BFFF/$DFFF/$FFFF` → `$4105/$4102/$4104`; DRAGON WARRIOR `$FFD9/$FDF4 INC $FFDF` → `$4104`. These are MMC1 reset RMW markers; `np_final` NOPs them (no functional bank write is lost; shim initialises REG0/state). Current Chessmaster has all 9 copies of its 12-byte reset RMW marker NOPed (0 literal patterns left in PRG). Solar Wars retains the hardware-proven `$8000/$8001` CNROM shim bytes and clear stub unchanged.

3. **CHR-RAM titles with G4 (`--no-external-chr-ram`) vs default (historical 1200-frame test):** Battle Chess and Indiana Jones went black/one-colour under G4, reproducing the board's black/wrong-tile snapshot symptom; other old CHR-RAM rows lost colours. Hardware writes remain unproven (T6a/T6b FAIL); the current image keeps only Metroid and Bad Apple as packed flash snapshots with `$2018` low VRWB bits 0 and IVRCH off (T3).

## 3. Flash-2 decision table (current rows)

| class | flash-1 observation | flash-2 action |
|---|---|---|
| T0 NROM/MMC3/CNROM (Alien 3, Batman, Bomberman, Solar Wars, SMB1, Nightshade) | expected working; bytes proven on board | if one fails, suspect hardware/contact before changing bytes |
| Native MMC3 T1 (Cptn Tubasa, Chip n Dale, Pinball Quest, Ninja Gaiden, Punch Out, Rampage, River City Ransom, Tetris, Mega Man Remastered) | native mapper path proven; new ROM/IPS not yet gameplay-observed on board | investigate only the failing title/ROM; do not weaken gates |
| Native NROM T1 (Excitebike, He-Man, Lode Runner, FRACTAL, HACK.PNG) | NROM path proven; new ROMs not yet gameplay-observed on board | investigate only the failing title |
| MMC1 CHR-ROM T2 (Chessmaster) | shim at `$0200`, reset RMWs NOPed; not board-seen | diagnose MMC1 shim/timer path before changing other rows |
| UxROM bank-convert T2 (Castlevania) | selector `$07CF` + ROM shim `$FF2A`; title/gameplay CHR sets baked; other scenes unverified | accept snapshot/convert limits or add verified scene CHR sets |
| New split/status cave T2 (Mighty Final Fight `$FD7C`, SMB3 `$E262`) | cvt HUD/status fixed; cave bytes not board-seen | revert SMB3 to proven bytes if cosmetic offset is acceptable, otherwise record board behavior |
| CHR-RAM packed snapshots T3 (Metroid, Bad Apple) | expected scene/colour-limited snapshots, not a mapper failure | accept snapshot limits or capture another static snapshot; no writable-CHR claim |

## 4. Flash checklist

1. The base `custom_rom/np_final_castlevania.bin` was successfully flashed
   and a full Pi readback matched
   `9d158b36…` exactly. On 2026-12-20 boot-screen variants
   `custom_rom/bin/marius.bin` (`bd2db04c…`), `jens.bin` (`8861a759…`), and
   `tobi.bin` (`46fb3129…`, on the replacement Macronix MX29GL128E) were
   flashed with two independent matching full Pi readbacks each, so the
   board now carries `tobi.bin`; keep base `9d158b36` as the fallback image.
   Before reflashing any image, verify its SHA-256 against its release sidecar
   and compare a full readback after writing.
2. After programming, compare a full readback SHA-256 against the target
   image (`9d158b36…` for base, the variant hash for a boot-art variant); do
   not play/flash if they differ.
3. Play the T0 rows first: Alien 3, Batman, Bomberman, Solar Wars, Super
   Mario 1, Nightshade. Then test every T1/T2/T3 row. Record every row
   outcome in `research/evidence/hw_observations.json` with `source=user` and
   the on-board image's SHA-256 (`46fb3129…` for `tobi.bin`, `8861a759…` for
   `jens.bin`, `bd2db04c…` for `marius.bin`, `9d158b36…` for the base); never
   infer a hardware result.
4. Do **not** flash `custom_rom/np_final_dynamic.bin`,
   `custom_rom/bin/marie.bin`, or any dynamic-CHR image; they are comparison
   images stamped NOT A FLASH CANDIDATE.
5. Expected T3 behavior: Metroid and Bad Apple are packed-snapshot rows and
   may be black/colour/scene-limited; that is the G4 snapshot class, not a
   mapper failure. Do not expect other unverified Castlevania scenes or
   Chessmaster/MFF/SMB3 cave behavior to be hardware-proven until tested.
