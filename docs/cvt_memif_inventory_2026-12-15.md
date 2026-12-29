# cvt memory-interface inventory (WP0, 2026-12-15)

Scope: read-only inventory of the current `vt18-240` model before WP1 instrumentation. No cvt source changes are in this commit. Labels: `A9-PRINTED`, `FLASH-PRINTED`, `IMAGE-PROVEN`, `HW-OBSERVED`, `CVT-MEASURED`, `INFERENCE`, `UNDETERMINED`.

## Sources and method

- Oracle: `QSS_RetroGamer_stock_rom.bin` SHA-256 `69981acb218a87f1d8586002c754dd29554bf6e454107af3784ac382a6853f08`.
- Fresh full-240 strict survey: `cvt_survey --rom QSS_RetroGamer_stock_rom.bin --manifest research/evidence/frozen_model/manifests/full240.tsv --probe 3600` (12 shards in parallel, 240/240 menu_ok, 0 faults). Feature bitmaps were unioned from all 240 `meta.txt` files. Capture hashes were not regenerated in this WP0-only run; the strict digest gate is part of WP1 onward.
- Datasheet text: VT18 A9 `research/evidence/menus/campaign5/lane_4/pdf_text/pNN.txt`; Spansion `docs/S29GL512N.PDF` (family sheet; S29GL128N 16 MiB is the fitted/board-reported density: `0x227E/0x2221/0x2201`).

## CPU address map (`$0000-$FFFF`)

| range | current cvt action | evidence | stock 240 exercise (`CVT-MEASURED`) |
|---|---|---|---|
| `$0000-$07FF` | `BoardMemory` internal 4 KiB RAM, default `full4k`; zero power-on fill; reads/writes direct. | `A9-PRINTED` p.2/p.4/p.15 (4 KiB program SRAM); power-on zero is `UNDETERMINED-BY-IMAGE` | **2048/2048 addresses read and written** (`$0000-$07FF`, all 8 pages complete). |
| `$0800-$0FFF` | Same 4 KiB RAM default. Optional gate decodes: `mirror2k` (`a & $07FF`), `mirror1k` (`a & $03FF`, degenerate), `page0f_alias_07` (`$0F00-$0FFF -> $0700-$07FF`), open-upper-bus/zero/ff, `stock-pages-only`, `stuck-bit0-upper`, `context-mirror2k` (Addendum 2). | `A9-PRINTED` p.2/p.4/p.15 say 4 KiB program RAM; p.7 program-memory map labels only `000H-7FFH Zero page stack`; p.15 draws `$0000-$0FFF` RAM and `$1000-$1FFF` `RAM($1000-$2000 Mapping)`. **Correction (Addendum 2 §1.5):** the p.10 `$4105&0x80` exchange note (`$0000-$0FFF`/`$1000-$1FFF`) is under **Video Memory Bank Mapping** / PPU address cases (pattern-table half swap), not CPU program-RAM decode, and is not evidence for CPU rows. The printed sheet does not settle `$0800-$0FFF`; upper decode is **UNDETERMINED**. **Addendum 3 correction (2026-12-16):** the old np9 T1 volume-coded RMS result is **DECODE-UNRELIABLE**; it is withdrawn as evidence. The count-coded 95197d62 run gave P1 T1 FAIL and T1b FAIL, and upper RAM `$0800-$0FFF` is **HW-OBSERVED unusable as independent RAM for launch state**. `mirror2k` is the conservative pre-flash gate model (INFERENCE, not proven). Page `$08` is stock-proven (all 256 bytes written, 69 addresses read); `1dd2cd8b` kept its slot/parameters in `$08C0-$08CF`. | Read **155** distinct addresses, write **256** distinct addresses. Writes are exactly page `$08` (`$0800-$08FF`, all 256 bytes, from BITHA id 124; GRADIRS/FOOTBALL/VIOLENT also write 2 bytes in page `$08`). Reads above `$07FF` below `$1000` by page: `$08`:69, `$09`:64, `$0A`:14, `$0E`:4, `$0F`:4. Pages `$0B-$0D` are not touched at all; see exact list below. |
| `$1000-$1FFF` | Current frozen model returns `open_bus_` on read and ignores writes (the pre-WP0 model previously mirrored `address & $0FFF`; changed earlier to open bus after np9 T1). | `A9-PRINTED` p.15 prints `RAM($1000-$2000 Mapping)`; the p.10 `$4105&0x80` exchange note is under **Video Memory Bank Mapping**/PPU addresses (see `$0800-$0FFF` row) and is not CPU-RAM evidence. Exact CPU mirroring is **UNDETERMINED**. The old open-bus inference came from the **decode-unreliable** np9 T1 RMS result; count-coded 95197d62 T1 FAIL does not validate it either. Do not treat the open-bus model as evidence. | Read **201** distinct addresses; **0** writes. Includes full-ish pattern `$1000-$1064`, `$1916-$1982`, `$1A38-$1F3D` bands; exact list below. |
| `$2000-$200F` | PPU register mirrors: `address & 7`; `$2000-$2007` implemented; `$2008-$200F` fold to same registers. | `A9-PRINTED` p.37-p.41; mirror fold is **INFERENCE** (not printed explicitly) | Reads: 6 distinct addresses ``$2000`, `$2001`, `$2002`, `$2003`, `$2005`, `$2007``. Writes: 8 distinct addresses ``$2000`, `$2001`, `$2002`, `$2003`, `$2004`, `$2005`, `$2006`, `$2007``. `$2004` is only written; `$2006` only written; `$2002` only read. |
| `$2010-$201F` | Extended PPU bank/control registers; `Ppu::read_extended/write_extended(address & 0x0F)`. Implemented bits documented in FROZEN_MODEL U17/U16 and A9 p.39-p.41. | `A9-PRINTED` pp.39-41; some bits unexercised (`UNDETERMINED-BY-IMAGE`) | Writes: `$2010, $2012-$2017, $2018, $201A` (exact values in histogram below). Reads: none through `$2010-$201F` (stock reads `$2007` for VRAM). |
| `$2020-$3FFF` | PPU register mirrors fold `address & 7` on both read and write. | **INFERENCE** (A9 only defines `$2000-$201F`; NES-style mirroring not printed) | No distinct access outside `$2000-$2007` recorded by feature recorder (mirrors would fold to same `$2000-$2007` bits). |
| `$4000-$4017` | Sound/APU/input registers: implemented subset per FROZEN_MODEL; unmodelled bits return open bus / warning. | `A9-PRINTED` pp.42-45; see FROZEN_MODEL | Read `11` addresses: ``$4000`, `$4001`, `$4002`, `$4003`, `$4006`, `$4007`, `$4010`, `$4014`, `$4015`, `$4016`, `$4017``; write `24` addresses: ``$4000`, `$4001`, `$4002`, `$4003`, `$4004`, `$4005`, `$4006`, `$4007`, `$4008`, `$4009`, `$400A`, `$400B`, `$400C`, `$400D`, `$400E`, `$400F`, `$4010`, `$4011`, `$4012`, `$4013`, `$4014`, `$4015`, `$4016`, `$4017``. |
| `$4018-$403F` | `$4018/$401C/$4030/$4034` etc handled partly; `$4020-$402F` XOP2 registers; `$4030/$4031/$4035` PCM/XOP2 controls; `$4034` DMA; `$4035` reads open/status. | `A9-PRINTED` pp.42-47; unexercised values `UNDETERMINED-BY-IMAGE` | Read ``$4018`, `$401C``; write ``$4018`, `$401C`, `$4030`, `$4034``. |
| `$4040-$40FF` | Most addresses fall through to open-bus latch; `$4044/$4045/$4048/$4049` are read-only side-effect-free addresses in current model? They fall through to final `return open_bus_` (unmodelled open-bus reads; older FROZEN_MODEL notes). | `UNDETERMINED` (no A9 register defined); open-bus **INFERENCE** | Reads: ``$4044`, `$4045`, `$4048`, `$4049``; writes: none. |
| `$4100-$411F` | `$4100-$410B` program/video bank registers (`ProgramMemory` + `MachineBus` bank map), `$410D` I/O port control read `address & 0x0F` in `external_ram_available()` (flash 16-bit disables ext SRAM), `$410F/$4112/$4113/$4116/$4118/$411C` partly implemented/open-bus; unmodelled `$41xx` warns once and open-bus. | `A9-PRINTED` pp.25-36; $410E/$410F/$412B/$412C deliberately unmodelled (U13, `IMAGE-PROVEN` by SPACE BASE); bank reset latches are `INFERENCE` | Read `1`: ``$4119``; write `18`: ``$4100`, `$4101`, `$4102`, `$4103`, `$4104`, `$4105`, `$4106`, `$4107`, `$4108`, `$4109`, `$410A`, `$410B`, `$410F`, `$4112`, `$4113`, `$4116`, `$4118`, `$411C``. Exact written values for `$4100-$410B/$411C` below; other written `$41xx` addresses (undocumented/extension/IO) are in exact list. |
| `$4120-$41FF` | Mostly unmodelled extension/LCD/IO registers; `$4125-$4128` PCM/relative address banks implemented; writes to unmodelled `$41xx` warn and are dropped; reads return open-bus. | `A9-PRINTED` pp.35-36 for PCM/relative; others `UNDETERMINED` | Read ``$412C`, `$4139``; write ``$4120`, `$4121`, `$4123`, `$412A`, `$412B`, `$412C`, `$412D`, `$4134`, `$4138`, `$4139`, `$413F`, `$4165`, `$4169``. |
| `$4200-$5FFF` | No device: returns open-bus latch; writes update open-bus latch only. | `UNDETERMINED`/open-bus `INFERENCE` | No feature recorder entry (not part of recorded categories); not touched by tracked feature categories. |
| `$6000-$7FFF` | Extension RAM area: default `sram_mode=a9` 8 KiB backing store indexed `(address-$6000)&0x1FFF`; unavailable when `$410D` D3:D0 = `$A` (flash 16-bit mode) per A9 p.28. Optional gate models `none/2k/4k/8k` and ext-window variants exist; default unchanged. | `A9-PRINTED` p.15/p.27/p.28; present `IMAGE-PROVEN` (U7: SMB3 + np9 probe at `$6100` work). **HW-OBSERVED 2026-12-16 (95197d62):** T2 class 4 real writable RAM, size 8K (fixed probe). | Read **133** distinct addresses, write **137** distinct addresses; exact lists below (identical to checked-in `exercised_set.json`). Page bands: reads `$60`:1, `$61`:7, `$70`:109, `$71`:14, `$7E`:2; writes `$60`:1, `$61`:8, `$70`:128. |
| `$8000-$FFFF` | Banked flash program/video aperture via `ProgramMemory` (A9 Tables B1-B4/C1-C2) and `SpansionFlash` read array. Reads fetch flash; writes do **not** reach flash in current cvt except the separate legacy-mapper compatibility decoder when `$410B.D3 FWEN=0`; flash write path is not connected yet (WP3). | `A9-PRINTED` pp.14-18/p.27 (FWEN); `FLASH-PRINTED` pp.15-18; legacy mapper destination map `INFERENCE` | All opcode fetches and operand reads are through this range (145 opcode bytes executed; exact union in `exercised_set.json`). Flash-space writes are not in old feature bitmaps; WP1 records them. |

## Exact stock RAM address sets

`$0000-$07FF`: all 2048 addresses read and written.

`$0800-$0FFF` distinct reads (155) by page:
- Page `$08` (69): `$0800`, `$0802`, `$0803`, `$0804`, `$0806`, `$0807`, `$0808`, `$080C`, `$0810`, `$0814`, `$0818`, `$081C`, `$0820`, `$0824`, `$0828`, `$082C`, `$0830`, `$0834`, `$0838`, `$083C`, `$0840`, `$0844`, `$0848`, `$084C`, `$0850`, `$0854`, `$0858`, `$085C`, `$0860`, `$0864`, `$0868`, `$086C`, `$0870`, `$0874`, `$0878`, `$087C`, `$0880`, `$0884`, `$0888`, `$088C`, `$0890`, `$0894`, `$0898`, `$089C`, `$08A0`, `$08A2`, `$08A4`, `$08A8`, `$08AC`, `$08B0`, `$08B4`, `$08B8`, `$08BC`, `$08C0`, `$08C4`, `$08C8`, `$08CC`, `$08D0`, `$08D4`, `$08D8`, `$08DC`, `$08E0`, `$08E4`, `$08E8`, `$08EC`, `$08F0`, `$08F4`, `$08F8`, `$08FC`
- Page `$09` (64): `$0900`, `$0904`, `$0908`, `$090C`, `$0910`, `$0914`, `$0918`, `$091C`, `$0920`, `$0924`, `$0928`, `$092C`, `$0930`, `$0934`, `$0938`, `$093C`, `$0940`, `$0944`, `$0948`, `$094C`, `$0950`, `$0954`, `$0958`, `$095C`, `$0960`, `$0964`, `$0968`, `$096C`, `$0970`, `$0974`, `$0978`, `$097C`, `$0980`, `$0984`, `$0988`, `$098C`, `$0990`, `$0994`, `$0998`, `$099C`, `$09A0`, `$09A4`, `$09A8`, `$09AC`, `$09B0`, `$09B4`, `$09B8`, `$09BC`, `$09C0`, `$09C4`, `$09C8`, `$09CC`, `$09D0`, `$09D4`, `$09D8`, `$09DC`, `$09E0`, `$09E4`, `$09E8`, `$09EC`, `$09F0`, `$09F4`, `$09F8`, `$09FC`
- Page `$0A` (14): `$0A00`, `$0A04`, `$0A08`, `$0A0C`, `$0A10`, `$0A14`, `$0A18`, `$0A1C`, `$0A20`, `$0A24`, `$0A28`, `$0A2C`, `$0A30`, `$0A34`
- Page `$0E` (4): `$0E0E`, `$0E0F`, `$0E10`, `$0E11`
- Page `$0F` (4): `$0FFC`, `$0FFD`, `$0FFE`, `$0FFF`

`$0800-$0FFF` distinct writes (256): all of page `$08` (`$0800-$08FF`), no writes in `$0900-$0FFF`.

`$1000-$1FFF` distinct reads (201), no writes:
- Page `$10` (59): `$1000`, `$1001`, `$1002`, `$1003`, `$1004`, `$100C`, `$100D`, `$100E`, `$100F`, `$1010`, `$1011`, `$1012`, `$1013`, `$1014`, `$101C`, `$101D`, `$101E`, `$101F`, `$1020`, `$1021`, `$1022`, `$1023`, `$1024`, `$102C`, `$102D`, `$102E`, `$102F`, `$1030`, `$1031`, `$1032`, `$1033`, `$1034`, `$103C`, `$103D`, `$103E`, `$103F`, `$1040`, `$1041`, `$1042`, `$1043`, `$1044`, `$104C`, `$104D`, `$104E`, `$104F`, `$1050`, `$1051`, `$1052`, `$1053`, `$1054`, `$105C`, `$105D`, `$105E`, `$105F`, `$1060`, `$1061`, `$1062`, `$1063`, `$1064`
- Page `$12` (1): `$12E5`
- Page `$14` (1): `$1485`
- Page `$15` (1): `$1585`
- Page `$19` (108): `$1916`, `$1917`, `$1918`, `$1919`, `$191A`, `$191B`, `$191C`, `$191E`, `$191F`, `$1920`, `$1921`, `$1922`, `$1923`, `$1924`, `$1925`, `$1926`, `$1927`, `$1928`, `$1929`, `$192A`, `$192B`, `$192C`, `$192D`, `$192E`, `$192F`, `$1930`, `$1931`, `$1932`, `$1933`, `$1934`, `$1935`, `$1936`, `$1937`, `$1938`, `$1939`, `$193A`, `$193B`, `$193C`, `$193D`, `$193E`, `$193F`, `$1940`, `$1941`, `$1942`, `$1943`, `$1944`, `$1945`, `$1946`, `$1947`, `$1948`, `$1949`, `$194A`, `$194B`, `$194C`, `$194D`, `$194E`, `$194F`, `$1950`, `$1951`, `$1952`, `$1953`, `$1954`, `$1955`, `$1956`, `$1957`, `$1958`, `$1959`, `$195A`, `$195B`, `$195C`, `$195D`, `$195E`, `$195F`, `$1960`, `$1961`, `$1962`, `$1963`, `$1964`, `$1965`, `$1966`, `$1967`, `$1968`, `$1969`, `$196A`, `$196B`, `$196C`, `$196D`, `$196E`, `$196F`, `$1970`, `$1971`, `$1972`, `$1973`, `$1974`, `$1975`, `$1976`, `$1977`, `$1978`, `$1979`, `$197A`, `$197B`, `$197C`, `$197D`, `$197E`, `$197F`, `$1980`, `$1981`, `$1982`
- Page `$1A` (5): `$1A38`, `$1A39`, `$1A3A`, `$1A3B`, `$1A3D`
- Page `$1B` (5): `$1B38`, `$1B39`, `$1B3A`, `$1B3B`, `$1B3D`
- Page `$1C` (5): `$1C38`, `$1C39`, `$1C3A`, `$1C3B`, `$1C3D`
- Page `$1D` (6): `$1D38`, `$1D39`, `$1D3A`, `$1D3B`, `$1D3D`, `$1DA5`
- Page `$1E` (5): `$1E38`, `$1E39`, `$1E3A`, `$1E3B`, `$1E3D`
- Page `$1F` (5): `$1F38`, `$1F39`, `$1F3A`, `$1F3B`, `$1F3D`

## Exact stock extension-RAM address sets (`$6000-$7FFF`)

Reads (133): `$6000`, `$6104`, `$610A`, `$610B`, `$610C`, `$610D`, `$610E`, `$610F`, `$7000`, `$7007`, `$700D`, `$700E`, `$7010`, `$7011`, `$7012`, `$7013`, `$7014`, `$7015`, `$7016`, `$7017`, `$7018`, `$7019`, `$701D`, `$7021`, `$7022`, `$7023`, `$7024`, `$7025`, `$7026`, `$7027`, `$7028`, `$7029`, `$702A`, `$702B`, `$702C`, `$702D`, `$702E`, `$702F`, `$7030`, `$7031`, `$7032`, `$7033`, `$7034`, `$7035`, `$7036`, `$7037`, `$7038`, `$7039`, `$703A`, `$7040`, `$7045`, `$7047`, `$704D`, `$704E`, `$7050`, `$7051`, `$7052`, `$7053`, `$7054`, `$7055`, `$7056`, `$7057`, `$7058`, `$7059`, `$705D`, `$7061`, `$7062`, `$7063`, `$7064`, `$7065`, `$7066`, `$7067`, `$7068`, `$7069`, `$706A`, `$706B`, `$706C`, `$706D`, `$706E`, `$706F`, `$7070`, `$7071`, `$7072`, `$7073`, `$7074`, `$7075`, `$7076`, `$7077`, `$7078`, `$7079`, `$707A`, `$707B`, `$7085`, `$708F`, `$70A1`, `$70A2`, `$70A3`, `$70A4`, `$70A5`, `$70AC`, `$70AE`, `$70BB`, `$70C9`, `$70CF`, `$70D7`, `$70DF`, `$70E0`, `$70E1`, `$70E3`, `$70E6`, `$70E7`, `$70E8`, `$70EC`, `$70ED`, `$70EF`, `$70F1`, `$70F3`, `$7109`, `$7117`, `$711F`, `$7120`, `$7121`, `$7123`, `$7126`, `$7127`, `$7128`, `$712C`, `$712D`, `$712F`, `$7131`, `$7133`, `$7EE2`, `$7EE3`

Writes (137): `$6000`, `$6103`, `$6104`, `$610A`, `$610B`, `$610C`, `$610D`, `$610E`, `$610F`, `$7000`, `$7001`, `$7002`, `$7003`, `$7004`, `$7005`, `$7006`, `$7007`, `$7008`, `$7009`, `$700A`, `$700B`, `$700C`, `$700D`, `$700E`, `$700F`, `$7010`, `$7011`, `$7012`, `$7013`, `$7014`, `$7015`, `$7016`, `$7017`, `$7018`, `$7019`, `$701A`, `$701B`, `$701C`, `$701D`, `$701E`, `$701F`, `$7020`, `$7021`, `$7022`, `$7023`, `$7024`, `$7025`, `$7026`, `$7027`, `$7028`, `$7029`, `$702A`, `$702B`, `$702C`, `$702D`, `$702E`, `$702F`, `$7030`, `$7031`, `$7032`, `$7033`, `$7034`, `$7035`, `$7036`, `$7037`, `$7038`, `$7039`, `$703A`, `$703B`, `$703C`, `$703D`, `$703E`, `$703F`, `$7040`, `$7041`, `$7042`, `$7043`, `$7044`, `$7045`, `$7046`, `$7047`, `$7048`, `$7049`, `$704A`, `$704B`, `$704C`, `$704D`, `$704E`, `$704F`, `$7050`, `$7051`, `$7052`, `$7053`, `$7054`, `$7055`, `$7056`, `$7057`, `$7058`, `$7059`, `$705A`, `$705B`, `$705C`, `$705D`, `$705E`, `$705F`, `$7060`, `$7061`, `$7062`, `$7063`, `$7064`, `$7065`, `$7066`, `$7067`, `$7068`, `$7069`, `$706A`, `$706B`, `$706C`, `$706D`, `$706E`, `$706F`, `$7070`, `$7071`, `$7072`, `$7073`, `$7074`, `$7075`, `$7076`, `$7077`, `$7078`, `$7079`, `$707A`, `$707B`, `$707C`, `$707D`, `$707E`, `$707F`

## Stock register addresses and written values

All distinct register-like addresses in `$4000-$41FF` read (20) and written (59):

- Reads: `$4000`, `$4001`, `$4002`, `$4003`, `$4006`, `$4007`, `$4010`, `$4014`, `$4015`, `$4016`, `$4017`, `$4018`, `$401C`, `$4044`, `$4045`, `$4048`, `$4049`, `$4119`, `$412C`, `$4139`
- Writes: `$4000`, `$4001`, `$4002`, `$4003`, `$4004`, `$4005`, `$4006`, `$4007`, `$4008`, `$4009`, `$400A`, `$400B`, `$400C`, `$400D`, `$400E`, `$400F`, `$4010`, `$4011`, `$4012`, `$4013`, `$4014`, `$4015`, `$4016`, `$4017`, `$4018`, `$401C`, `$4030`, `$4034`, `$4100`, `$4101`, `$4102`, `$4103`, `$4104`, `$4105`, `$4106`, `$4107`, `$4108`, `$4109`, `$410A`, `$410B`, `$410F`, `$4112`, `$4113`, `$4116`, `$4118`, `$411C`, `$4120`, `$4121`, `$4123`, `$412A`, `$412B`, `$412C`, `$412D`, `$4134`, `$4138`, `$4139`, `$413F`, `$4165`, `$4169`

Written value sets (union over 240 titles; `$2000-$2007`, `$2010-$201A`, `$4100-$411F`, `$4030/$4031/$4035`; counts of values not expanded unless small):

| address | written values |
|---|---|
| `$2000` | 47 distinct values: `$00`, `$01`, `$02`, `$04`, `$05`, `$08`, `$0A`, `$0C`, `$10`, `$11`, `$12`, `$14`, `$15`, `$18`, `$28`, `$2A`, ... , `$B5`, `$B8`, `$D0`, `$D1` |
| `$2001` | `$00`, `$02`, `$06`, `$08`, `$0A`, `$0E`, `$10`, `$18`, `$1A`, `$1E` |
| `$2003` | `$00` |
| `$2005` | 256 distinct values: `$00`, `$01`, `$02`, `$03`, `$04`, `$05`, `$06`, `$07`, `$08`, `$09`, `$0A`, `$0B`, `$0C`, `$0D`, `$0E`, `$0F`, ... , `$FC`, `$FD`, `$FE`, `$FF` |
| `$2006` | 256 distinct values: `$00`, `$01`, `$02`, `$03`, `$04`, `$05`, `$06`, `$07`, `$08`, `$09`, `$0A`, `$0B`, `$0C`, `$0D`, `$0E`, `$0F`, ... , `$FC`, `$FD`, `$FE`, `$FF` |
| `$2007` | 256 distinct values: `$00`, `$01`, `$02`, `$03`, `$04`, `$05`, `$06`, `$07`, `$08`, `$09`, `$0A`, `$0B`, `$0C`, `$0D`, `$0E`, `$0F`, ... , `$FC`, `$FD`, `$FE`, `$FF` |
| `$2010` | `$00`, `$C6` |
| `$2012` | 70 distinct values: `$00`, `$03`, `$04`, `$08`, `$0C`, `$10`, `$14`, `$18`, `$19`, `$1A`, `$1C`, `$1E`, `$22`, `$2A`, `$34`, `$44`, ... , `$CC`, `$E0`, `$E4`, `$FF` |
| `$2013` | 55 distinct values: `$00`, `$01`, `$04`, `$05`, `$09`, `$0D`, `$11`, `$15`, `$19`, `$1B`, `$1D`, `$1F`, `$23`, `$2B`, `$35`, `$45`, ... , `$CD`, `$E1`, `$E5`, `$FF` |
| `$2014` | 45 distinct values: `$00`, `$02`, `$05`, `$06`, `$0A`, `$0E`, `$12`, `$16`, `$1A`, `$1C`, `$1E`, `$20`, `$24`, `$2C`, `$34`, `$46`, ... , `$CE`, `$E2`, `$E6`, `$FF` |
| `$2015` | 170 distinct values: `$00`, `$01`, `$03`, `$04`, `$05`, `$06`, `$07`, `$08`, `$09`, `$0A`, `$0B`, `$0C`, `$0D`, `$0E`, `$0F`, `$10`, ... , `$CF`, `$E3`, `$E7`, `$FF` |
| `$2016` | 35 distinct values: `$00`, `$02`, `$04`, `$08`, `$0C`, `$10`, `$14`, `$1C`, `$20`, `$21`, `$24`, `$26`, `$2C`, `$30`, `$34`, `$36`, ... , `$B8`, `$C0`, `$C8`, `$E0` |
| `$2017` | 35 distinct values: `$00`, `$02`, `$04`, `$06`, `$0A`, `$0E`, `$12`, `$16`, `$1E`, `$22`, `$26`, `$28`, `$2E`, `$32`, `$36`, `$38`, ... , `$BA`, `$C2`, `$CA`, `$E2` |
| `$2018` | `$00`, `$10`, `$20`, `$30`, `$40`, `$50`, `$60`, `$70` |
| `$201A` | 57 distinct values: `$00`, `$01`, `$02`, `$04`, `$06`, `$0E`, `$15`, `$16`, `$1E`, `$25`, `$26`, `$2E`, `$35`, `$36`, `$3E`, `$44`, ... , `$EE`, `$F5`, `$F6`, `$FE` |
| `$4100` | `$00`, `$02`, `$03`, `$12`, `$13`, `$22`, `$23`, `$31`, `$33`, `$42`, `$43`, `$44`, `$52`, `$55`, `$66`, `$67`, `$76`, `$77` |
| `$4101` | 36 distinct values: `$00`, `$07`, `$08`, `$0E`, `$10`, `$16`, `$1A`, `$1F`, `$20`, `$27`, `$2F`, `$30`, `$3C`, `$40`, `$47`, `$4F`, ... , `$C1`, `$CF`, `$D0`, `$D1` |
| `$4102` | 37 distinct values: `$00`, `$01`, `$07`, `$08`, `$0E`, `$10`, `$16`, `$1A`, `$1F`, `$20`, `$27`, `$2F`, `$30`, `$3C`, `$40`, `$47`, ... , `$C1`, `$CF`, `$D0`, `$D1` |
| `$4103` | 124 distinct values: `$00`, `$01`, `$02`, `$03`, `$04`, `$05`, `$06`, `$07`, `$08`, `$09`, `$0A`, `$0B`, `$0C`, `$0D`, `$0E`, `$0F`, ... , `$EF`, `$F5`, `$F9`, `$FA` |
| `$4104` | `$01`, `$1A`, `$1F`, `$20`, `$27`, `$2F`, `$40`, `$47`, `$4F`, `$5C`, `$60`, `$64`, `$6F`, `$74`, `$84`, `$8C`, `$94`, `$97`, `$AC`, `$B7`, `$C0`, `$C1`, `$CF`, `$D0`, `$D1` |
| `$4105` | `$00`, `$01`, `$02`, `$03`, `$04`, `$05`, `$06`, `$07` |
| `$4106` | `$00`, `$01` |
| `$4107` | 132 distinct values: `$00`, `$02`, `$03`, `$04`, `$05`, `$06`, `$07`, `$08`, `$09`, `$0A`, `$0B`, `$0C`, `$0D`, `$0E`, `$0F`, `$10`, ... , `$F6`, `$F8`, `$FA`, `$FC` |
| `$4108` | 118 distinct values: `$00`, `$01`, `$02`, `$03`, `$05`, `$07`, `$09`, `$0B`, `$0D`, `$0F`, `$11`, `$13`, `$15`, `$17`, `$19`, `$1B`, ... , `$F7`, `$F9`, `$FB`, `$FD` |
| `$4109` | 117 distinct values: `$00`, `$02`, `$04`, `$06`, `$08`, `$0A`, `$0C`, `$0E`, `$10`, `$12`, `$14`, `$16`, `$18`, `$1A`, `$1C`, `$1E`, ... , `$F8`, `$FA`, `$FC`, `$FE` |
| `$410A` | 117 distinct values: `$01`, `$03`, `$05`, `$07`, `$09`, `$0B`, `$0D`, `$0F`, `$11`, `$13`, `$15`, `$17`, `$19`, `$1B`, `$1D`, `$1F`, ... , `$F9`, `$FB`, `$FD`, `$FF` |
| `$410B` | `$01`, `$02`, `$03`, `$04`, `$05`, `$80` |
| `$410F` | `$DF`, `$FF` |
| `$4112` | `$00`, `$0A`, `$14`, `$28`, `$40`, `$50`, `$70`, `$80`, `$A0`, `$B8`, `$C0`, `$DC`, `$E0`, `$EE` |
| `$4113` | `$05`, `$77` |
| `$4116` | `$00` |
| `$4118` | `$06` |
| `$411C` | `$05`, `$07`, `$C5` |

## PPU address space (accessed via `$2006/$2007` and internal fetches)

| PPU address range | current `ppu_vram_read/write` action | evidence | stock exercise |
|---|---|---|---|
| `$0000-$1FFF` (XRC=0) | If IVRCH (`$4105.D5=1`) internal 2 KiB CHR (`address & 0x07FF`); else if VRWB!=0 Type 1, cartridge 8 KiB writable CHR window; else external video flash via LUT (A9 Tables A3-A6) and `SpansionFlash` array read. Writes to read-only flash path are ignored. | `A9-PRINTED` pp.10-13/p.39-41; internal extent `A9-PRINTED` p.2/p.23/p.26; external CHR strap `UNDETERMINED-BY-IMAGE` | Stock CPU-visible writes only through `$2007` / rendering; stock never sets `$2018` VRWB nonzero (`$2018` written `$00/$10/.../$70` all VRWB=0). Video flash physical fetch set is not in old feature bitmaps; WP1 adds exact video read footprint. |
| `$2000-$3EFF` (XRC=1) | Internal 2 KiB nametable RAM via `nametable_offset` (`$4106` mode); writes also alias internal CHR in shared model. | `A9-PRINTED` p.7/p.23/p.37-41; nametable write alias `IMAGE-PROVEN` 240 | Stock accesses nametables through `$2006/$2007`; exact VRAM offsets not in old features (WP1). |
| `$3F00-$3FFF` (XRC=1) | Palette RAM, 256-byte indexing `ad - 0x1F00` (no 3F10 mirror in code); 64-entry A9 layout. | `A9-PRINTED` p.7/p.19/p.24; reset contents `UNDETERMINED-BY-IMAGE`; palette RGB `UNDETERMINED-BY-IMAGE` (FCEUX) | Stock writes/reads palette via `$2007`/rendering; exact offsets not in old features (WP1). |
| PPU register pulls `$2002/$2004/$2007` | `$2002` live status; `$2004` OAM read; `$2007` buffered VRAM read; `$2005/$2006` shared latch; `$2000` NMI polarity image-proven. | `A9-PRINTED` pp.37-41; image decisions in FROZEN_MODEL U2/U12 | Exact CPU register sets above (`$2000,$2001,$2002,$2003,$2005,$2007` read; `$2000-$2007` write). |

## Stock bank-register values and combinations

- Static launch descriptor bank registers (`launch_map_240.json`, 240 rows):
  - `$4100`: `$02` x3, `$03` x25, `$12` x4, `$13` x51, `$22` x3, `$23` x97, `$31` x1, `$33` x9, `$42` x9, `$43` x8, `$44` x2, `$52` x17, `$55` x2, `$66` x6, `$67` x1, `$76` x1, `$77` x1
  - `$4105`: `$00` x240
  - `$410B`: `$01` x4, `$02` x9, `$03` x5, `$04` x109, `$05` x113
  - `$4107`: 116 distinct launch values (range `$00`..`$FC`)
  - `$4108`: 116 distinct launch values (range `$01`..`$FD`)
  - `$4109`: 117 distinct launch values (range `$00`..`$FE`)
  - `$410A`: 117 distinct launch values (range `$01`..`$FF`)
  - `$411C`: `$05` x240
- Program blocks (`$4100` high nibble) at launch: `{0: 28, 1: 55, 2: 100, 3: 10, 4: 19, 5: 19, 6: 7, 7: 2}`; video blocks (low nibble): `{1: 1, 2: 36, 3: 190, 4: 2, 5: 2, 6: 7, 7: 2}`; PS (`$410B` low 3 bits): `{1: 4, 2: 9, 3: 5, 4: 109, 5: 113}`; PQ2EN (`$410B` D6) always 0.
- Dynamic write histograms show `$4100` values 00,02,03,12,13,22,23,31,33,42,43,44,52,55,66,67,76,77; `$4105` 00-07 (stock launch always 00); `$4106` 00/01; `$4107` 126 values, `$4108` 127, `$4109` 127, `$410A` 127; `$410B` 01-05 and 80 (TSYNEN set in some titles); `$411C` 05/07/C5. Full histograms are in each survey `meta.txt` and `exercised_set.json`.

## Stock flash physical ranges

- Boot/reset/menu: physical `$078000-$07FFFF` (reset block pages `$3C-$3F`, XRESINIP=0; reset vector at `$07FFFC`), with menu descriptors/titles in the image's `$06xxxx` region (IMAGE-PROVEN layout).
- Static launch descriptors map vectors across all eight 2 MiB physical blocks (`vector_page_phys` min `$107FFC`, max `$E5FFFC`; entry physical min `$106BA4`, max `$E5FAA3`); block counts: `{0:28,1:55,2:100,3:10,4:19,5:19,6:7,7:2}` titles. Exact runtime per-title physical read ranges (code, data, video fetches) are not recorded by the pre-WP0 `features` recorder; WP1 instrumentation adds `(bank state, CPU address)->physical` and video physical footprints. This item is therefore **UNDETERMINED** at WP0 and will be populated in the WP1 report.

## Discrepancy found in checked-in `exercised_set.json`

The checked-in summary says `recorded_ram_address_counts: {cpu_ram_read: 2304, cpu_ram_write: 2304}`, `cpu_ram_above_07ff: {read: 256, write: 256}`, `cpu_ram_mirror_1000_1fff: {read: 101, write: 0}`. The fresh 240-title feature union measured here gives:

- Writes: **2304** distinct = 2048 low + 256 page `$08` (matches `2304 = 2048 + 256` and the `above_07ff write:256` count).
- Reads: **2404** distinct = 2048 low + 155 in `$0800-$0FFF` + 201 in `$1000-$1FFF`. The checked-in `cpu_ram_read:2304` appears to have copied the write count; `above_07ff read:256` is not the union of read addresses (155 below `$1000`; 356 if `$1000-$1FFF` included); `mirror_1000_1fff read:101` disagrees with the measured union of 201. Exact per-address sets are in the sections above. The external RAM lists (133/137) match the checked-in file exactly.

## WP0 unresolved / WP1 hooks

- Exact power-up read-before-write addresses: not recorded yet (WP1).
- Exact runtime bank-register state + CPU-address -> physical flash combinations, video flash reads, flash-space writes, and bank-switch latencies: WP1 instrumentation.
- Upper RAM decode variants beyond `full4k`/`mirror2k`/`page0f_alias_07`: WP2 lattice. **Addendum 3 (2026-12-16):** np9 T1/T2/T3 are **decode-unreliable** (volume-coded RMS) and must not be cited as alias evidence; `mirror2k` is the conservative pre-flash gate model (INFERENCE), and 95197d62 count-coded T1/T1b FAIL shows `$0800-$0FFF` is unusable for launch state. Exact CPU `$1000-$1FFF` mirroring remains UNDETERMINED.
