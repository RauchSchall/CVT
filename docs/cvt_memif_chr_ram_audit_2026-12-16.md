# CVT memory-interface T6a/T6b CHR-RAM audit (2026-12-16, Addendum 3)

Evidence labels: **A9-PRINTED**, **HW-OBSERVED**, **CVT-MEASURED**,
**INFERENCE**, **UNDETERMINED**.  This is an audit of the probe and the cvt
model, not a new hardware result.

## 1. What T6a and T6b actually compare

Both routines run in the P1 probe copied below `$0800` (`PROBE_ORIGIN=$0208`);
they use only CPU registers and PPU ports, no CPU RAM at `> $07FF`.

| Test | Register setup before write | `$2006/$2007` writes | Readback / pass condition |
|---|---|---|---|
| **T6a** | `$2018 = $01` (VRWB=1), `$2010 = $00`; `$4105` unchanged (`$00` from loader); `$4100` remains T2's `$70` (low nibble 0); `$410A=$3E`, `$4107=$3F` from T2 | PPU `$0000 <- $A5`, `$1000 <- $5A`, `$1FFF <- $3C` through `$2006/$2007` (XRC=0 external video path) | dummy read + read at each of `$0000`, `$1000`, `$1FFF`, compare `$A5/$5A/$3C`; PASS iff all three match |
| **T6b** | `$2018 = $00`, `$4105 = $20` (IVRCH=1); `$2010` remains `$00`; `$4100` remains `$70` | PPU `$0000 <- $A5`, `$0400 <- $5A` through `$2006/$2007` (XRC=0) | dummy read + read at `$0000`, `$0400`, compare `$A5/$5A`; PASS iff both match |

Neither test touches any CPU address `>= $0800`, and neither uses upper RAM
for its own code or scratch.  Their failures therefore cannot be explained by
the Addendum 3 finding that `$0800-$0FFF` is unusable as independent RAM.

T6a also omits `$4105` reset and leaves T2's `$4100=$70` / bank-register
state in place.  T6b leaves T2's `$4100=$70` in place but selects IVRCH.

## 2. What A9 prints

- A9 p.4: internal program SRAM is 4 KiB; internal video RAM is 2 KiB;
  external video memory is expandable.  Pin `X67CSB` is described as low
  active for "Address 6000H~7FFFH or cpu address 8000H~FFFFH and OA24=1".
- A9 p.7/p.15: program map labels `$6000-$7FFF` "Extension RAM area"; p.15
  also prints `RAM($1000-$2000 Mapping)` for CPU program memory (not settled
  by the data).
- A9 p.8 Table A1: `$2006` first byte D5 = `XRC`; when `XRC=0` under one-bus
  mode, `AD[12:0]` plus video bank settings select external video memory;
  when `XRC=1`, `AD[12:0]` address internal video memory.
- A9 p.11-13 Tables A3-A6: video address `VA[24:21]` comes from
  `$4100.D3:D0`; `VA20:18` from `$2018.D6:D4`; `VA17:10` from
  `$2012-$2017`/`$201A`; `EVA12:10` from `$2018.D2:D0` (VRWB) in CPU R/W
  mode.  Table A3 maps `OA24=VA24` in Type 1/2.
- A9 p.26: `$4105.D5 IVRCH`: "Internal VRAM to be Character RAM Enable.
  Enable the internal VRAM to be vector and character RAM both."
- A9 p.39: `$2007` is "Data read from/written to the Video RAM or ROM".
- A9 p.41: `$2018` D6:D4 = VA20:18, D3 = BKPAGE, D2:D0 = `VRWB2:VRWB0`
  ("Video bank when accessing video data").

Stock 240 evidence (`docs/cvt_memif_inventory_2026-12-15.md`,
`research/evidence/frozen_model/CHR_RAM_VRWB.md`):

- Stock writes `$2018` only as `$00,$10,$20,$30,$40,$50,$60,$70`: **VRWB
  is always 0** (low three bits zero).
- Stock writes `$4105` only values `$00-$07`: **IVRCH (D5) is always 0**.
- The stock oracle therefore never exercises either T6a or T6b path.  Their
  expected values come solely from cvt's own model.

## 3. What cvt currently assumes

`cvt/src/machine_bus.cpp` / `.hpp`:

- `internal_chr_enabled()` = `($4105 & $20) != 0 && ($2011 & $08) == 0`.
  When true, any XRC=0 `$2007` read/write (CPU **or** PPU) aliases
  `ppu_.vram_[address & $07FF]` (the shared 2 KiB internal VRAM).
- `external_chr_ram_enabled()` = `no_external_chr_ram == false &&
  ($2018 & $07) != 0 && ($2010 & $18) == 0`.  When true, XRC=0 reads/writes
  use a separate 8 KiB `board_.chr_ram_` array indexed by `address & $1FFF`
  (and pattern fetches use the same array).
- Otherwise XRC=0 reads follow the A9 Tables A3-A6 video LUT into the
  Spansion flash array; writes go nowhere (read-only flash path).

The source comments themselves label the VRWB strap `UNDETERMINED-BY-IMAGE`
and the readback redirection as an implementation choice.  No stock
observation validates either condition.

## 4. Reading the 95197d62 hardware FAILs

- **T6a FAIL (HW-OBSERVED):** with `$2018=1`, `$2010=0`, `$4105=0`, XRC=0
  `$2007` write/readback does not return the written bytes on this board.
  Possible explanations (all INFERENCE until tested):
  1. VRWB is a video-address bank field (as A9 p.41/Table A5 describes), not
     a writable-enable; writes still go to the read-only flash path and
     readback returns flash data.
  2. A board strap/size/offset condition is required (A9 p.4 `X67CSB` /
     `OA24=1`, or another `$4100`/`$2018` high-bank combination); T6a did
     not exercise such a combination (`$4100=$70`, `$2018=$01`).
  3. The internal 2 KiB path / external SRAM wording does not match cvt's
     separate 8 KiB `board_.chr_ram_`.
  T6a FAIL therefore **falsifies the cvt model for the T6a register setup**,
  not the existence of a CHR-RAM window in some other setup.
- **T6b FAIL (HW-OBSERVED):** with `$4105=$20`, `$2018=0`, XRC=0 writes/
  readbacks at PPU `$0000/$0400` do not return the written bytes.  A9 p.8
  places XRC=0 on the external video path; A9 p.26 only says IVRCH makes the
  internal VRAM both vector and character RAM.  T6b does not test XRC=1
  (`$2006 >= $2000`) writes or a rendered fetch, so the hardware may either
  route pattern fetches differently or require a different CPU access.
  cvt's unconditional XRC=0 redirect is **unvalidated** and contradicted by
  this hardware result for this sequence.
- **Partial correct tiles:** Mega Man/Bionic/etc. render some correct tiles,
  but the custom image packs CHR snapshots into those titles' flash video
  windows (`final_build.py` writes `chr_ram.bin`/`chr_best.bin`; the packed
  image has nonzero data at their video physical addresses).  Thus correct
  chunks do **not** prove that runtime `$2007` uploads landed in writable
  RAM; they are also consistent with the fallback flash path showing a
  static snapshot while dynamic uploads fail.  Conversely, an upload landing
  at a wrong bank/offset remains possible.  **UNDETERMINED (INFERENCE).**
- **Template/video overlap hazard (INFERENCE):** Battle Chess's video window
  is physical `$E00000`, the same physical page used by the loader template
  blob (`$E00000`), and its video low nibble is 7 (`VA24=0` with the current
  `$4100` formula).  This image-side collision should be audited separately
  before drawing CHR conclusions for that title.

## 5. Required follow-up probe (not flashed)

Add T6c/T6d/T6e to the fixed diagnostic probe, count-coded like the others:

1. **T6c readback sweep:** with `$4105=0`, iterate `$2010` in `{0, $18}` and
   `$2018` low VRWB in `{0,1,2,...7}`; write/readback PPU `$0000/$0400/$1000/
   $1FFF`; report first failing combinations (index-coded) and whether
   readback returns the written byte, zero, or a flash byte.  Also vary the
   `$4100` low nibble (including bit 3 combinations) and `$2018` D6:D4.
2. **T6d internal-IVRCH:** with `$4105=$20`, test both XRC=0 (`$0000/$0400`)
   and XRC=1 (`$2000/$2400`) writes, read back through matching addresses,
   and render a test tile whose pattern is changed by the write; toggle
   `$2011.D3` EVRAMEN.
3. **T6e external-SRAM-as-CHR:** if a writable window is found, verify whether
   it aliases CPU `$6000-$7FFF` (write through `$2007`, read CPU SRAM and
   vice versa), and report the mapping/size (which 1 KiB/4 KiB bank the PPU
   fetches versus where `$2007` lands).  Explicitly test `OA24`/`VA24`
   combinations in A9 Tables A3-A6; mark any result INFERENCE until
   HW-OBSERVED.
4. **Rendered pattern check:** after writing a known 8x8 tile to a chosen CHR
   bank, disable upload, render one frame with BG/sprite using that bank, and
   compare to the expected tile before concluding a mapping/offset error.

Until a probe proves it, CHR-RAM write/fetch behaviour remains **INFERENCE/
UNDETERMINED**, and the eight EXP CHR-RAM rows stay out of the release
candidate.
