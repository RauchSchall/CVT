# Shim repair: agent instructions (2026-12-12)

Source: docs/np_launch9_hardware_findings_2026-12-12.md, tools/custom_nes/mapper_shim.py,
tools/custom_nes/loader_v2.py, cvt/src/program_memory.cpp, cvt/src/machine_bus.cpp, A9 p.26/p.27.

## Prompt

Task: repair the non-working RAM mapper shims so the MMC1, UxROM, CNROM and VRC titles in
custom_rom/np_launch9.bin run on real hardware, not just in cvt. Zero-flash proof first, then ONE
flash image. Do not re-review the whole repo.

READ FIRST: docs/np_launch9_hardware_findings_2026-12-12.md,
research/evidence/hw_contract/probe_audio_decode.md, research/evidence/hw_contract/uxrom_cvt_finding.md,
research/evidence/hw_observations.json, tools/custom_nes/mapper_shim.py, tools/custom_nes/loader_v2.py,
cvt/src/program_memory.cpp (physical_address_uncached), cvt/src/machine_bus.cpp (legacy_mapper_write
~L284 and the $8000+ branch of write() ~L780).

### Ground truth (HW-OBSERVED, image sha fefcfd0b...)
- Works: NROM (Bomberman, Mario 1, Bomberman rows A/B/F/G/C) and MMC3 (Alien 3, Batman, SMB3).
  All of these SKIP the shim copy.
- Fails: MMC1 Battle Chess / Bionic Commando / Metroid (black), UxROM Mega Man (black),
  UxROM Castlevania (boots, garbled tiles, no sound), CNROM Solar Wars (black), VRC Contra GS (black).
  All of these copy shims into RAM $0A20-$0F9F.
- cvt passes all of them. So the cause is something cvt models differently from silicon, not only
  shim arithmetic. The hardware matrix is your regression oracle.

### Correction to the findings doc (verify, do not trust)
The doc says the UxROM shim "never adds the group base". Under cvt's own bank formula
(page = ($410A & pq_mask) | (bank & tpa_mask); ps=2 gives pq_mask $F0, tpa_mask $0F) with
$410A=$E0 and $410B=$82, the shim's $4107=A*2 resolves to $E0|(A*2 & $0F), i.e. $E0/$E1, $E2/$E3,
... which are the correct group-relative pages. The fixed windows (0xFE/0xFF) resolve to $EE/$EF,
the last 16 KiB of a 128 KiB group. The doc's table compares register values with page values.
Step 0 settles this.

### Step 0 (cvt, no flash)
For Castlevania (id 3) and Mega Man (id 17), log after every write to $4107-$410B the physical
address cvt computes for $8000/$A000/$C000/$E000, and compare with the packer's layout of that game
bank. Report match/mismatch per bank. Mismatch = the doc is right, fix as the doc says. Match (my
expectation) = arithmetic is not the cause; continue.

### What the 7 failing titles share and the 6 working ones do not
- H1 (rank 1): shim code/state lives in $0800-$0FFF. Working rows never touch it. Probe T1 only
  shows $1000-$1FFF does not alias the low 4 KiB; check exactly which addresses T1 tests. If silicon
  mirrors $0800-$0FFF onto $0000-$07FF (NES style), the loader's shim copy lands on the launch blob
  ($0B00 <-> $0300 etc.), the RAM clear, STATE and so on. cvt has a flat 4 KiB RAM and cannot show
  this. It also explains CNROM, whose shim only writes CHR registers.
- H2: runtime direct writes to $4107/$4108 (and $2012-$2017) with FWEN=0. Every hardware-proven
  RUNTIME bank switch goes through the $8000/$8001 aperture; direct $41xx writes are proven only in
  the launch sequence. cvt treats the aperture as a pass-through onto $4107/$4108 (an INFERENCE
  labelled in machine_bus.cpp), so it cannot tell the difference. A9 p.27: "When FWEN is 1 then the
  old program method won't active."
- H3: unpatched raw $8000+ stores. cvt's legacy_mapper_write absorbs them; silicon decodes them
  differently and can flip $4105.COMR6 or $4106. Coverage gaps in mapper_shim.py: patch(),
  patch_static() and patch_cfg() convert STA abs (0x8D) only. No STA abs,X/Y, no STX/STY in the
  static paths, no RMW forms except MMC1 reset NOPs, and dynamic patch_sites only covers sites that
  executed during bring-up.
- H4: cvt starts RAM at 0, silicon is random. STATE $0F00-$0F0B (MMC1 REG0 must be $0C), the VRC
  shadows/arrays and MMC2 state are only valid if the loader initialises them after its clear.
- Fix regardless (static findings): MMC1 apply_prg treats (REG0&$0C)==$08 as the 32 KiB path, but
  control bits 3:2 are 0/1 = 32 KiB, 2 = fix first / switch $C000, 3 = fix last / switch $8000. Only
  mode 3 is right. np6 copies ALL shims unconditionally with overlapping footprints (VRC $0A20+480
  abuts MMC2 $0C00; P91 $0BC0, P163 $0CF8 and MMC5 $0800 overlap others; VRC_LOW $0F40 vs
  MMC2_STATE $0F40). Each title must copy only its own shim.

### Step 1: make cvt reproduce the hardware matrix (opt-in flags, default behaviour unchanged)
- G1 --strict-aperture: for non-MMC3/NROM titles any legacy_mapper_write is a FAIL; print pc,
  address, value and the candidate patch site.
- G2 --ram-mirror-0800 (mirror $0800-$0FFF onto $0000-$07FF) and --ram-init=random|ff|aa with a seed.
- G3 --no-runtime-direct-bank: with FWEN=0, ignore $4107-$410A writes after the launch hand-off, so
  only the aperture changes banks.
- Acceptance: over np_launch9 the gate (or combination) must FAIL exactly Battle Chess, Bionic,
  Metroid, Contra GS, Solar Wars, Mega Man, Castlevania and PASS Alien 3, Batman, SMB3, Bomberman,
  Mario 1. Report which gate reproduces which failure and its symptom (Castlevania: garbled, not
  black). Each gate is justified by an A9 page, IMAGE-PROVEN stock behaviour, or labelled INFERENCE.
  Do not tune a gate to the matrix by fiat.

### Step 2: stock oracle
Search the stock image (QSS_RetroGamer_stock_rom.bin, launch_map_240.json) for (a) any hardware-proven stock
title that bank-switches at runtime by direct $4107/$4108 writes with FWEN=0, (b) any stock code or
data at RAM addresses >= $0800, (c) how stock handles MMC1/UxROM-origin titles (FROZEN_MODEL s6 says
"the same RAM shims"). Use stock shim placement and bank-write style as the template. Label results
IMAGE-PROVEN or "not found".

### Step 3: repairs, driven by which gate(s) reproduced the failure
- H1: move shim code and state out of $0800-$0FFF to a place proven on silicon. Preferred: in-ROM in
  free space of the game's last (fixed $E000) bank, with a few state bytes in RAM the game provably
  never writes (cvt write-set over attract/gameplay scripts). NOT $6000-$7FFF (probe T2 failed).
- H2: emit aperture-shaped writes in the shim ($8000<-6, $8001<-page; $8000<-7, $8001<-page+1,
  preserving $4105 D6/D7), or set FWEN=1 and use direct writes with every raw store neutralised.
  Use whichever the probe shows working.
- H3: extend the patchers to all store and RMW opcode forms. Emit a static+dynamic coverage report
  per title: every $8000-$FFFF store site is patched or proven never executed. A cvt run per title
  with --strict-aperture must show 0 raw writes.
- H4: the loader explicitly initialises all shim state after clearing (MMC1 REG0=$0C etc.).
- Fix the MMC1 control-mode decode and copy only the title's own shim.
- Keep the doc's other items: Row D real Bomberman bytes, distinct-period probe tones, row E2.

### Step 4: ONE flash image that covers the hypotheses at once
The chip is unsoldered and flashes are rare. For each mapper family include A/B variants: A = current
shim in current RAM, B = repaired variant(s) for each live hypothesis (Castlevania, Mega Man,
Metroid, Solar Wars, Contra GS: V1 relocated in-ROM shim, V2 aperture-write shim). Keep the 6 working
titles as regression rows. Probe row: T1b non-aliasing map ($0000,$0400,$07FF,$0800,$0A20,$0F60,
$0FFF,$1000) with address-unique patterns in both directions; TW = runtime direct $4107 write then
read a per-page marker through $8000; TA = same through the aperture; each result a distinct-PERIOD
beep (not volume only); probe code and tables in internal RAM only. Whatever the hardware says, at
least one variant per family should run and the probe names the cause for the next iteration.

### Step 5: report
Per mapper family: cvt gate result before/after, what changed, evidence label (A9-PRINTED /
IMAGE-PROVEN / INFERENCE / UNDETERMINED), expected hardware outcome per row. Record the np9 matrix in
research/evidence/hw_observations.json. Keep the audio patch out. Do not change default cvt behaviour.
