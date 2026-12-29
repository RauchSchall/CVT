# CVT port ledger

## Target and scope

CVT is the C++20 port of the VT18 machine used by the Python `vt18-240`
execution model. A9 is authoritative for hardware behavior; shipped-image
compatibility choices remain explicitly labelled inferences.

The CPU is the VT18's documented 6502 core plus only the bounded VT18
firmware opcode inventory. This is not a generic 65C02 emulator.

## Porting sequence

1. ROM loader and bounded VT18 CPU.
2. A9 program-memory banking and reset-vector straps.
3. CPU bus, RAM and fixed-image IRQ/input behavior.
4. PPU registers, video banking, timing and renderer.
5. SDL2 runtime video/audio presentation and host controller input.
6. Remaining dot-exact PPU fetch fidelity.
7. Other legacy mapper variants and differential acceptance against the
   Python reference workload.

The runtime interface remains an arbitrary `.bin` path, optional JSON
instruction trace, deterministic `--input-script`, `--frames`, and BMP frame
capture. No diagnostic UI feature creep.

## Implemented

- C++20 ROM loader and bounded VT18 CPU core, including A9 `$7C` JMP
  `(Oper,X)` (p.58) and a selectable Python 6502 CLI/SEI/PLP interrupt-mask latency model.
  The fixed `vt18_240menu` profile keeps immediate I updates and uses the
  Python legacy cycle model (2-cycle taken branches, no indexed-read page
  penalty); the alternate `irq_latency="6502"` mode delays CLI/SEI/PLP I
  changes by one instruction. C++ exposes both profile switches.
- A9 program-memory Tables B1-B4, both reset-vector straps, CPU RAM aliases,
  bank-register writes, configurable A9 IRQVS selection for both IRQ and NMI
  vectors, and the 16-bit-mode SRAM gate.
- XRESTB warm reset: restore program/PPU/timer/IRQ/DMA/PCM/IO/UIO state while
  preserving CPU RAM, external RAM, VRAM, OAM, palette, host button masks and
  external pin inputs; `Machine::reset()` also resets CPU and cycle state.
- PPU control/mask/status, OAM, scroll/address latches, extended registers,
  delayed PPUDATA reads, base 341-dot frame/vblank/NMI timing, selectable
  live/sticky VSYN boundary behavior, selectable A9 sprite-status flag gating
  (off by default; enabled in the menu compatibility profile), and the
  fixed-profile pipeline-style sprite-overflow/sprite-0-hit path with render gate.
- A9 video-memory Tables A3-A5 and C2: COMR7 window inversion, VB0S,
  video bank 2, normal/CPU-RW extension addressing, VA34 insertion and
  horizontal/vertical/one-page internal nametable addressing.
- A9 Type 1–4 character addressing is implemented with distinct
  background/sprite/CPU fetch classes. BKEXTEN/SPEXTEN select Type 2/4;
  Type 3/4 use the Table A3 VA shift and insert VA34 at OA4. Background EVA
  comes from HV/BKPAGE plus attribute BG4/BG3; sprite EVA from OAM D4:D2;
  CPU EVA from `$2018.D2:D0`. The 16×8 sprite path uses Type 3/4 address
  layout while retaining 2bpp decoding. `$2010` sprite mode follows A9
  p.57: D2=1/D0=1 is 16-pixel 4-colour for all sprites; D5=0/D2=1/D0=0 is
  8-pixel 16-colour; D5=1/D2=1/D0=0 uses OAM D4 per sprite; D2=0 is
  ordinary 4-colour.
- A9 background vertical wrap (p.19/p.20): one background page is 32x30
  patterns - the low 960 bytes are tile indices and `0x3C0-0x3FF` holds the
  attribute bits - so the vertical position wraps after 30 tile rows (240
  lines) and tile rows 30/31 are never displayable.  In vertical-scrolling
  mode (`$4106.D0=1`) the wrap toggles the AD11 page bit (`VCOOR6`,
  `$2000.D1`).  The previous linear 256/512-pixel mask sampled the attribute
  bytes for the first 16 lines and delayed the page flip from line 1 to line
  17, displacing the playfield by 16 scanlines (SMB3 world map, Chessmaster,
  Maniac Mansion) while OAM sprites stayed at absolute Y.  FCEUX implements
  the same rule (`Fixit1`: wrap when coarse Y reaches row 29).  Coarse rows
  30/31 are only reachable when a game writes them directly (Metal Gear sets
  the `$2005` vertical byte to 248, i.e. coarse 31): the hardware keeps those
  rows, advances 30 -> 31 and wraps 31 -> 0 *without* toggling the page bit,
  then resumes 30-row cycles.  A plain 240-pixel modulo breaks that case, so
  `vertical_rows()` implements the increment rule directly.  The
  `background_opaque` sprite-0 path uses the same rule so status detection
  matches the drawn background.  Cross-checked against FCEUX after the fix:
  SMB3 aligns at the 224-line crop offset with only 133 pixels differing by
  more than 48/255, Chessmaster 4648 -> 475, Maniac 5113 -> 2737, TMNT
  4820 -> 4117, while Metal Gear, Metroid, Bionic, Alien 3 and SMB World are
  bit-identical to before.
- A9 background address generation is an explicit fetch pipeline.  The
  display origin is initialized from `$2005` fine/coarse X/Y plus the
  `$2000`/`$4106` page selection.  Once per effective 8-pixel tile, at
  `(x + origin_x) & 7 == 0` (not screen `x % 8`), the renderer
  fetches the nametable byte, attribute byte and pattern bytes into a
  latch; the next eight pixels decode that latch.  `$2001` background
  disable invalidates the latch.  Raster `$2000`/`$2005` writes are read
  at the next tile boundary, so they cannot retroactively change an
  already-latched tile.  A completed `$2006` write sets the A9 p.38
  display-origin alias: `AD10/AD11` pages, `AD9:5` coarse Y, `AD4:0`
  coarse X, with D5/XRC supplying VSCROL2 and D4/AD12 supplying VSCROL1.
  The remaining fine bits come from the `$2005` scroll state captured in
  the `$2006` event at completion: VSCROL3 from the vertical byte and
  HSCROL3:1 from the horizontal byte.  Prior-line replay therefore uses
  the captured scroll, not the live PPU scroll.  Visible writes anchor at
  the write line and horizontal-blank writes at the following line.  The
  anchor dot and the eight-pixel fetch cadence are INFERENCE because A9
  does not print them.  The shared `$2005`/`$2006` latch state is replayed
  with each raster event.
  The completed-frame VRAM baseline is the frame-end contents, matching the
  Python `ppu_vram_timing="journal"` renderer: all visible-time nametable
  writes (including writes made while rendering is forced blank) and
  internal-CHR writes are unwound to their old values and replayed at their
  line, while VBlank writes are already present when the frame renders.
  Nametable writes still become visible on the following scanline.  The
  frame-end/VBlank snapshot choice is a Python-reference alignment
  INFERENCE; A9 does not define it.  See
  `research/evidence/followup/background_fetch.md` and
  `research/evidence/followup/rampage_hud.md`.
- XRC=0 pattern reads from the same flash image; XRC=0 writes are ignored in
  the fixed profile (`chr_ram_internal=off`). XRC=1 accesses internal VRAM
  and palette. CPU PPUDATA reads select the A9 CPU-R/W extension path when its
  BKEXTEN and display/VBlank gate are active.
- A9 $4014/$4034 DMA transfer-size/target decode and 16/64/128-byte
  block-stop behavior.
- A9 p.37 `$2001` mapping is explicit: D4=`$10` sprite enable,
  D3=`$08` background enable, D2=`$04` sprite left-edge, D1=`$02`
  background left-edge, D0=`$01` grayscale. The renderer/status paths
  already follow this; a proposed D4-background/D3-sprite reversal was
  swept and rejected (134/235 original captures changed, id 128 became
  blank). `cvt_renderer_test` locks the A9 table.  Raster-event frames
  no longer skip a scanline when sprites are disabled at line start; the
  per-pixel replayed `$2001` mask controls mid-line sprite enable and
  left-edge unclip.
- A9 `$4016` D0-D2 XQ0-XQ2 output latches; `$4016/$4017` joystick reads plus injectable A9 peripheral inputs (`$4016.D1` floppy, `.D2` microphone, `$4017.D1-D4` floppy data).
  The eight-button order is the observed firmware contract, not a printed
  A9 bit sequence. C++ also ports Python's parallel register mode,
  active-low/active-high board polarity, XJOYSEL/XJOYSELB internal-versus-
  external selection, and explicit raw external pin levels; defaults remain
  serial/internal/active-low. C++ also ports Python's opt-in A9 `$410D`
  parallel I/O port model and `$412B/$412C` UIO selector/data/pin models,
  including explicit unknown-input faults and the deterministic LFSR replay.
- A9 $411C.D7 CPU5M selection with fractional PPU-dot accumulation and
  XF5OR6 NTSC/PAL frame-line selection.
- A9 $4101-$4104 scanline timer preload/start/IRQ-enable/acknowledge flow.
  A9 labels D7 `TSYNEN` at both `$4101` (p.25) and `$410B` (p.27) and gives
  no precedence rule. The compatibility profile uses the full written byte
  as the preload and takes `TSYNEN` from `$410B.D7`; this is an explicit
  software-evidence inference: Batman writes `$4101=$A9` and the original
  menu writes `$97/$CF`, and their IRQ boundaries are the full byte. A
  timer write below `$80` with `$4101.D7=0` and `$410B.D7=1` is unambiguous
  under both printings.
  Timer progression follows Python's `tick_ppu_scanline` path: one count
  per visible scanline, with the A9 `$4104` interrupt gate independent of
  counter progression. The custom image opts into the `ad12-rise` model
  with `$0F7D=$A5`; this is an explicit inference (A9 names the AD12 source
  but not the fetch order or filter). The original image keeps the legacy
  one-per-visible-line path. The IRQ latch is exposed through `$4015.D5`.
- A9 p.6 names the timer IRQ `TIMIRQB` with vector `$FFF0/$FFF1`, not the
  generic 6502 `$FFFE`. `$411C.D0` (`IRQVS`) selects `0:$FFFX` or `1:$0FFX`
  (p.32). The shipped `vt18-240` profile intentionally ignores `IRQVS` as a
  compatibility inference; its ROM `$FFF0/$FFF1` reads `$FFFF` and the RAM
  vector page reads zero, so no timer ISR is available. Do not route the
  scanline/PCM/frame latches through `$FFFE` or `$FFF0` without a real ISR.
- Punch-Out MMC2 CHR latch (compatibility model): MMC2 selects its two 4 KiB
  CHR banks by *fetch address*, not by a timer - the PPU switches to the
  `$FD`/`$FE` bank when it fetches a tile with that index.  When the shim
  posts `$0F7C=$A5`, the bus captures the raw `$B000/$C000/$D000/$E000`
  stores (the shim does not see every write) into `$0F41`/`$0F42` (`$FD`/
  `$FE` for the low window) and `$0F43`/`$0F44` (high window), carries them
  in `ScanlineState`, and the renderer owns a fetch-order latch: it flips on
  visible background fetches, the two dummy fetches at each scanline end,
  and sprite fetches in OAM order, and re-applies the latched banks after
  every scanline snapshot restore.  The latch persists across scanlines and
  frames.  The earlier fixed scanline schedule (banks at lines 0/96/239) was
  removed: it forced the wrong bank because the real register values differ
  from the ones the shim published.  Punch-Out's fight frame now matches the
  reference for every fighter sprite, the playfield and the HUD; the only
  residual is animated crowd tiles whose nametable bytes differ (game-state
  phase).  Titles without the mailbox keep the previous code path.
- Custom-image CHR-RAM seed: the `$0F7E=$A5` mailbox marks the seed pending;
  the first internal CHR read or write (after IVRCH is enabled) applies it,
  using the loader-programmed `$2018/$2016/$2017` window.  Bytes already
  written live to internal CHR are never overwritten by the seed.
  Nametable writes only count as live CHR bytes in the A9 shared-VRAM model
  (see the next entry); in the custom 8 KiB model they are separate stores.
  This is a compatibility inference; A9 specifies no power-on/seed contents.
- Stock-NES mapper CHR latch (`set_nes_scanline_mapper_latch`, enabled by the
  custom-image `$0F7E=$A5` handshake; compatibility inference, FCEUX is the
  reference): the mapper's CHR window is sampled once per scanline.  A
  `$2010-$2017` window write made while a line is displayed is therefore in
  effect for that whole line, and a write in HBlank (dot >= 256) waits for the
  next line, whose `ScanlineState` snapshot carries it.  `$4105` is part of
  the same latch and is sampled for the whole line regardless of its dot:
  Contra switches its CHR set across a HUD tile row ($2012-$2017 and $4105
  split across lines 39/40 and 41/42) and otherwise renders one scanline of
  HUD glyphs from the stale 4 KiB window - the bad line moved between frames,
  which looked like a flickering scanline.  CHR-RAM data writes (`$2007` to
  $0000-$1FFF) keep the previous-line rule; `test_mid_scanline_internal_chr_event`
  asserts it.  The A9 profile keeps the documented per-tile fetch pipeline
  (mid-line writes affect later tiles on the same line).  Tests:
  `test_nes_scanline_mapper_latch_visible_write`,
  `test_nes_scanline_mapper_latch_hblank_write`,
  `test_nes_scanline_mapper_latch_bank_bit_visible`.
- Custom-image register aliasing (`Ppu::set_a9_extended_modes`, enabled off by
  the `$0F7E=$A5` handshake): the mapper shim reuses `$2010-$2017` as VRC2b/
  MMC CHR-bank registers, but A9 reads the same bytes as display modes
  (`$2010`: BG/sprite extension enabling, 16-colour sprites, VT colour table;
  `$2011`: BG EVA source / EVRAMEN).  A bank number that happened to have
  those bits set - Contra's level sets `$2010=$44` - silently switched the
  renderer into A9 4bpp sprite mode, so the HUD life icons decoded through the
  wrong pattern layout and appeared as font glyphs.  The NES profile now
  ignores the mode bits (`extended_mode0/1()` return 0) while the A9 profile
  and the 240-in-1 image keep the documented semantics.  Test:
  `test_nes_mapper_registers_disable_a9_modes`.
- Mapper-latch burst tail: a `$4105/$2012-$2017` burst whose first write lands
  in the visible period owns the whole scanline, including writes made in its
  HBlank tail; a burst that starts in HBlank still belongs to the next line.
  The sprite pass applies the line's burst before decoding any sprite, so a
  sprite cannot straddle two CHR windows.  Without the tail rule one scanline
  of Contra's level (line 44, a 24-86 px row under the tree line) used the
  previous CHR set.  Test: `test_nes_mapper_latch_burst_tail`.
- Stock-NES sprite-0 hit (`$2002.D6`, `Ppu::set_sprite0_hit_enabled`, enabled
  by the custom-image `$0F7E=$A5` handshake; compatibility model, FCEUX is the
  reference): the scanline tracer sets D6 on every visible line on which OAM
  sprite 0 (the first comparison sprite) has an opaque pattern pixel, with the
  background-and-sprites-enabled and left-clip checks applied.  D6 is cleared
  by a `$2002` read and in the pre-render line, as on hardware.  VT18 has no
  sprite/background overlap comparator, so the *exact* hit pixel is not
  modelled: D6 becomes visible at the start of the sprite's line.  Games use
  the hit to time a mid-frame split, and without it the poll loop
  `LDA $2002 / ASL / BPL` only falls through at the next vblank - Contra's
  level-intro pan then ran its scroll split every other frame (the screen
  advanced, snapped back, advanced further, snapped back), Super Mario Bros'
  status-bar split moved, and Castlevania lost its screen split.  With the
  model: Super Mario Bros 7,287 -> 24 px, Castlevania 475-669 -> 0 px, and
  Contra's intro pan is now an exact 1 px/frame slide matching FCEUX.
  Test: `test_sprite0_hit_status`.

  The fixed `vt18-240` model uses the A9 pipeline path
  (`MachineBus::update_a9_status`) instead of the custom-image handshake.
  A9 p.38 calls `$2002.D6` the priority indicator and does not gate it on
  the `$2001` display bits, so the pipeline evaluates the sprite-0/BG
  overlap even when display is off (`mask & 0x18 == 0`); the BG-enable and
  left-clip gates still apply whenever display is on. IMAGE-PROVEN by
  CHINESE CHECKERS (id 248), whose raster sync at `$E1F0` waits for D6
  while `$2001 = 0`: it was solid black and is now its six-player board,
  and it is the only capture-hash change in the full 240 set. See
  `research/evidence/frozen_model/U2C_PRIORITY_INDICATOR.md`.
- Background split timing: a mid-line `$2005`/`$2000` change is latched for
  the next scanline; it cannot alter pixels already fetched on the current
  line, and the next line's scanline snapshot already carries the new state.
  A completed `$2006` still redirects the rest of the current line's fetch
  sequence, but its anchored vertical origin starts on the following line.
  The previous rule (`anchor = dot > 255 ? line+1 : line`) advanced the origin
  one line early whenever an HBlank write was recorded at dot <= 255 because
  of CPU/PPU cycle phase, which put Alien 3's status panel one scanline high
  and Maniac Mansion's credits split on the wrong line.  `mask`, `palette`,
  OAM, bank, CHR and extended-register events remain dot-accurate.
- Background scroll provenance follows FCEUX's old-PPU `Fixit2` model: while
  rendering, a `$2005`/`$2000` write only installs the horizontal bits
  (`TempAddr & 0x041f`) at the next scanline.  The frame-start vertical
  origin keeps advancing one line at a time, so a mid-frame `$2005` Y write
  changes the *next* frame, not the current one (Mighty Final Fight's
  playfield split).  A completed `$2006` still forces the full x/y/page
  origin immediately (plus the captured VSCROL3 bit); a later `$2005` there
  only replaces the horizontal component and must not cancel the `$2006`
  vertical origin (Batman Flash and Nightshade's bottom HUD splits).  When
  the `$2006` completes during visible pixels with rendering off and the
  next scanline re-enables rendering, the blanked line counts as already
  advanced (Nightshade's HUD appears one line earlier); an HBlank `$2006`
  still anchors at `line + 1`.  `ctest` locks the vertical-ignore,
  vertical-survives-`$2005`, and blanked-enable cases in
  `cvt_temporal_renderer_test`.
- VRC2b/Contra 1 KiB CHR: VRC2b exposes eight independent 1 KiB CHR selects
  but VT18 offers two 2 KiB windows plus four 1 KiB windows, so a
  register-level mapping can make only one half exact.  Contra needs both (its
  level-select map is background in the upper 4 KiB, its sprites are in the
  lower, and gameplay hits unpaired banks in both).  The build therefore bakes
  each CHR set the game actually uses as one contiguous `[R0..R7]` 8 KiB block
  in the duplicated second half of that title's video sub-block; with COMR7
  (`$4105.D7=1`) the four 1 KiB windows give `R0..R3` exactly and `$2016`/
  `$2017` point at composite+4/+6, which are consecutive `(R4,R5)` and
  `(R6,R7)` by construction.  The shim matches the live `R0..R7` against a
  generated hash table and falls back to the previous heuristic (relocated to
  `$0C80` so no patched JSR target moves) when no set matches.  The set list is
  trace-derived data produced by `tools/custom_nes/gen_vrc_composites.py`, not
  hand-written bank constants.
- Custom-image internal CHR-RAM storage (`Ppu::set_internal_chr_separate`,
  enabled by the `$0F7E=$A5` handshake): the packed cartridge models a
  dedicated 8 KiB CHR-RAM chip, so internal character reads/writes address a
  separate `internal_chr_` array and nametable `$2006/$2007` writes cannot
  corrupt CHR tiles.  A9 p.4/p.23/p.26 describe only 2 KiB of internal video
  RAM shared between nametables and character RAM; the default profile keeps
  that A9 alias (`vram_` offsets `0x0000-0x1FFF`, overlapping the nametables
  at `0x0000-0x07FF`) and the shipped 240-in-1 image never sets the mailbox.
  This is a named compatibility inference for NES CHR-RAM titles, not claimed
  silicon behavior.  Before it, custom CHR-RAM titles re-uploaded nametables
  over CHR tiles `$00-$7F`, producing the "text garbled, map fine" artifact
  seen in Castlevania, Bionic Commando, Metal Gear, Zelda and Maniac Mansion.
- Custom-image `$4106` nametable arrangement: A9 p.27 defines `$4106.D0` as
  0=horizontal / 1=vertical scrolling, and A9 p.23 wires horizontal to VIDEO
  AD10 and vertical to AD11.  The rendered page pairs are therefore `D0=0`
  -> `$2000/$2400` (A B A B, the NES *vertical* mirroring bit) and `D0=1`
  -> `$2000/$2800` (A A B B, the NES *horizontal* mirroring bit).  The
  loader, MMC1 and VRC shims previously copied the NES bit directly, which
  was inverted and made half of every scrolling level alias the other half
  (SMB World showed the title screen ghosted over 1-1).  They now map NES
  vertical -> `$4106.D0=0` and NES horizontal -> `1`, matching the MMC2,
  MMC3 and MMC5 shims and the repository's own A9 `nametable_offset`.
- Custom-image CHR-RAM compatibility: A9 IVRCH (`$4105.D5`) still selects
  internal CHR RAM. When the custom loader posts `$0F7E=$A5` with D5 set,
  CVT seeds the 8 KiB internal CHR window from the captured `chr_best`
  snapshot in flash before execution; subsequent `$2007` writes remain
  authoritative. This is an image/captured-state inference, not a new A9
  register rule. Without the seed, internal CHR starts zero and text/sprite
  tiles garble.
- A9 $4010-$4013 PCM register latches, $4015 DWS/PCM start/stop status,
  duration/repeat/end-IRQ behavior, and $4017.D6 clock IRQ enable/acknowledge
  with NTSC/PAL/CPU5M frame-period timing. Raw PCM and DWS sample-data DMA are implemented in the C++ runtime below.
- The custom-image/stock-MMC3 path uses MMC3 counter semantics: `$C001`
  requests a reload that occurs on the next A12 edge (not an immediate A9
  `$4102` load), and the counter reloads the new latch on that edge.
  A9-native `$4101-$4104` writes remain unchanged.  This removes the
  spurious second split in Mighty Final Fight.
- Fixed-profile MMC3-shaped old-program write forwarding, implemented as
  an explicit inference because A9 documents FWEN/old-program mode but not
  the MMC3-shaped destination map.  Legacy `$A000.D0` is forwarded directly
  to `$4106.D0` (no inversion), matching the shipped image and Python
  reference.  A9 defines `$4106.D0` directly (0=horizontal, 1=vertical)
  but not this legacy translation.  The previous inversion put C++ in the
  opposite nametable arrangement for Alien 3 and Punisher.
- Opcode-fetch-only swap45/Cheertone transforms and the observed $411C
  compatibility selector. A9 p.32 explicitly calls D6 UNUSED; this mapping
  is not claimed as VT18 silicon behavior.
- Fixed-profile $A131 write no-op.
- Cycle-stamped XOP1 register events and 44.1 kHz synthesis, gated by A9
  $4030.OP1L and DA1. Writes take effect
  at the first PCM sample boundary. Capture is
  enabled only when an audio device opens; headless execution leaves it disabled.
  XOP1 channel-C 3EN/3EL beat timing follows A9; its waveform and the noise polynomial remain model inferences.
- A9 $4030/$4031 direct 8-bit PCM DAC path on XOP2, with the documented DP,
  DA2 and OP2L gates. SDL audio is stereo: XOP1 on the left, XOP2 on the right.
  The host conversion treats the unsigned DAC code as centered at 0x80; the
  datasheet specifies the 8-bit data register but not the analog transfer curve.
- PCM DMA now fetches raw sample bytes from flash at the A9 $4010 rate table,
  emits timestamped XOP2 DAC events, and handles $4013 length, $4010 repeat/IRQ,
  $4030 start-address bits, PCMBEN and the $4125-$4128 high/relative banks.
  The $4013 low-nibble decode is interpreted as +1 by default or +16 with PCML
  to match A9's stated 4081/4096-byte maxima. The relative-bank '+' terms in
  A9 p.8 are arithmetic additions (the fields overlap). Low-window
  ($0000-$7FFF) PCM base mapping without PCMBEN remains a compatibility
  inference.
- DWS now uses a 7-bit XOP1 DAC with a one-bit delta stream, LSB-first
  shift order, +/-2 saturated steps and eight bits per fetched byte. A9 gives
  the initial amplitude, rate table and slope-decoder role but not this exact
  algorithm; it is an explicitly labelled VT02+ DPCM-family inference, not a
  VT18-specific A9 fact. The byte-buffer prefetch phase and CPU-stall timing
  are not specified in A9 and are not invented here. $4015 re-enable while a
  transfer is active follows the VT02+ DMC-family no-restart behavior.
- XOP2 Rhythm A/B, envelope and noise registers ($4020-$402F), $4035 enable and low-nibble length-status flags, and the XOP2 DA2/OP2L output gates are implemented. XOP2 reuses the XOP1 channel synthesis model; its envelope waveform remains a compatibility inference. XOP1 and XOP2 length flags now expire from their A9 single/continuous and BCLK1/BCLK2 timing controls.
  A9 p.51 also names
  $4015.D5 for the 4096-byte length option, while p.44 assigns PCML to
  $4030.D5 and the p.45 $4015 write table leaves D5 unused. The implementation
  follows the explicit $4030 PCML field; the conflicting p.51 reference
  remains an A9 documentation ambiguity.
- SDL2 256x240 video window using the temporal software renderer, keyboard
  input for both controller ports, headless fallback, Ctrl-C/window-close
  termination, optional JSON instruction PC/opcode/cycle trace, deterministic
  frame-indexed controller scripts, and dependency-free BMP frame capture.
- `Machine::run_frames` stops cleanly if the CPU halts; the working-image
  smoke test loads the repository's `QSS_RetroGamer_stock_rom.bin`, runs and renders 120 consecutive frames
  and checks that the rendered RGB output is not a flat backdrop. The working-image integration test uses Python `vt18_240menu` cycle timing and follows `tests/test_240menu_return_reset.py`: enter genre 1, select list row 2, press START for 20 frames, require the `$6103` game-return flag, then verify XRESTB returns to the same list row and a subsequent reset returns to the grid. The separate `tests/test_launch_handoff.py` evidence concerns the boot/reset stub's vector to page-0 data; it does not disprove the native menu-loader path exercised by the return/reset test.

## Round 40 equivalence check

Target used for the differential: Python `VT18Bus(menu_profile="vt18_240menu",
scanline_state_model="per-scanline", ppu_vram_timing="journal",
compat_palette="nes-2c02-std")`.  CVT deliberately combines the menu
CPU/status bundle with the temporal renderer and the standard palette; the
Python menu bundle by itself is legacy/frame-end/classic.  This hybrid is the
documented compatibility target, not a hardware claim.  The RGB table was
later replaced by the captured FCEUX 2.6.5 default palette (2026-12-02); the
round-40 equivalence is about frame timing, palette indices and bank state,
not the RGB triples.

Fixed during the check:
- `configure_vt18_240menu` uses the A9 live/preserve `$2002` model: reads
  return the current status and only reset the `$2005/$2006` command
  sequence; they do not clear VSYN. The custom loader's `$0F7E=$A5`
  handshake still selects read-to-clear for stock NES titles. Earlier text
  claiming the menu profile used clear-vsync is superseded.
- The modeled `$4100-$411F` set matches Python's register file.  Unmodeled
  addresses such as `$410C/$410E/$410F/$4112-$4117/$4119-$411F` are open bus
  and do not enter the bank-register array; `$410E/$410F` remain the optional
  I/O port model.  A9 defines additional SPI/RS232/CON/ADC/voice registers in
  this range; the open-bus treatment is a fixed-profile/Python compatibility
  choice, not an A9 claim.
- ROM/operand reads do not overwrite the legacy open-bus latch (Python
  `open_bus_model="legacy"`).
- The renderer's visible sprite line is `OAM Y + 1`, matching Python; the
  previous raw-Y path shifted sprites up one line.  A9 does not print this +1
  offset, so the renderer offset is a shipped-image/Python compatibility
  inference, not an A9 fact.

Verification: 1,000,000 instructions with identical PC/A/X/Y/SP/P; sampled
state and frame hashes equal for 1,800 no-input frames and 1,000 frames with a
menu/launch input schedule; 23/23 local tests.  See the measured baseline
below.  Dot-exact PPU fetch timing remains a fidelity gap, not a speed target.

## Explicitly inferred / not yet implemented

- Program-bank reset latches and zero-filled RAM are the vt18-240 profile,
  not A9-published power-on values.
- Active-high NMI follows shipped vendor firmware; A9 p.37's D7 note
  contradicts it. The polarity is isolated in the PPU constructor.
  A9 p.38 keeps `$2002.D7` live and does not define NMI retriggering, so the
  PPU keeps a separate NMI-request latch: set at scanline 241, cleared by a
  `$2002` read and at pre-render, and used only for the "enable NMI while
  blanking" retrigger. IMAGE-PROVEN by BOAT RACE (id 13), which reads
  `$2002` at `$D1C9` before restoring NMI at `$D1DD`; using the live bit
  instead nested its handler until the stack overwrote `$01D2` and it
  returned into `$C001`. With the latch the full 240 set has 0 faults;
  BLOB BUSTER, FIRE DRAGON and SURFACE FIRE also leave their static/blank
  state. See `research/evidence/frozen_model/U2_NMI_LATCH.md`. Original
  wait triage: 47's `$34` NMI counter advances; 97/128 are ordinary
  `$2002` vblank handshakes; 256 reaches normal `$828A` gameplay in one
  trace and shows a later/optional `$039A` wait in another, not a universal
  `$2002` hang. No `$2002` policy change was made.
- CPU-R/W extension timing uses VBlank/display-off and the $2010 extension
  gate; exact dot boundary is a model interpretation.
- The fixed profile does not mirror $3F10/$3F14/$3F18/$3F1C (VT18 has no
  palette alias).  Stock NES titles do rely on that alias, so the
  custom-image `$0F7E=$A5` handshake enables it (`palette_mirror_3f10_`):
  Super Mario Bros and He-Man set the sky/backdrop by writing `$3F10` after
  `$3F00`, and Contra sets its black HUD backdrop the same way.  The shipped
  240-in-1 image never posts the mailbox and keeps the VT18 no-mirror model.
- The fixed target's old-program forwarding is implemented. The Punch-Out
  compatibility path is the fetch-order MMC2 latch above, gated by the shim's
  `$0F7C=$A5` mailbox.  `cvt_legacy_mapper_test` covers the `$0F7C`/`$0F7D`
  separation; `test_mmc2_background_sentinel_fetch_latch` and
  `test_mmc2_sprite_sentinel_order` cover the latch itself.  This is a
  compatibility inference, not an A9 hardware feature.
- The custom-image MMC3 scanline counter uses the opt-in `ad12-rise` model,
  enabled by `$0F7D=$A5`. It is an explicit inference: A9 names the AD12
  source but does not specify the complete fetch order or the nine-dot
  low-run filter. The original image never writes `$0F7D` and keeps the
  legacy one-event-per-visible-line path.
- The renderer consumes per-scanline PPU/OAM/palette/bank snapshots and
  visible-time internal VRAM write journals. Status evaluation follows the
  Python per-scanline pipeline path; full data-fetch side effects and exact VT18 dot timing remain unported.
- Sprite pattern/OAM/bank state uses the scanline snapshot; same-line CHR/
  extended/OAM writes do not apply by sprite display X.  Only `$2001` mask and
  palette writes remain pixel-timed.
- `$4016` reads while XQ0/strobe is high hold button 0 without shifting.
  Custom-image `$0F7F=$A5` latches active-low input even with `$4100=0`, and
  the latch survives warm reset.
- Position-timestamped raster journal: visible writes to `$2000/$2001/
  $2005/$2006`, `$2010-$201F`, `$4100/$4105/$4106`, palette/OAM and
  internal CHR RAM are tagged with the current PPU line/dot and replayed by
  the renderer at that horizontal position. `$2010-$201F` use a distinct
  extended-register event and direct `Ppu::write_extended`; they are not
  routed through `$4100`. The sprite pass restores the scanline snapshot
  before every OAM-priority sprite and replays that scanline's events with a
  fresh cursor, so sprite 63 at a larger X cannot consume an event before
  sprite 0 at a smaller X. A frame with no events keeps the existing per-line
  path and byte cache; event frames bypass the cache so bank changes cannot
  serve stale CHR. Nametable and internal-CHR writes retain the established
  next-scanline visibility journal, now layered on the frame-end VRAM
  baseline so VBlank HUD updates are not one frame late. The A9 `$4106`
  polarity (0=horizontal, 1=vertical) is unchanged.
- Render-scoped CHR/VRAM byte cache: address/mode/va34 keyed and cleared at
  every scanline boundary. It is bypassed for mailbox-gated MMC2 frames
  because the fetch-order latch changes the CHR bank keyed only by address.
  Event frames use the uncached fetch path. Controlled menu-frame benchmark (100 renders): 9.92 ms
  -> 5.59 ms per frame (1.77x) with an identical frame hash.
- Program-memory 8 KiB page-offset cache, refreshed on every bank-register
  write/reset; it removes the repeated A9 B1-B4 bank decode from each opcode
  and operand fetch.  The generic `MachineBus::read` also takes a ROM fast
  path before the PPU/IO/legacy dispatch, and `update_sound_status` returns
  immediately when no XOP1/XOP2 status bit is active.
- Measured 1,800-frame boot on this host (same cycles; no render loop):
  pre-cache ~3.4 s -> page cache ~1.9 s -> ROM fast path/sound guard ~1.4 s
  (about 2.4x combined).  These are host measurements, not a hardware claim.
- The default C++ A9 profile selects `cycle_model=documented`; the SDL frontend and Python-matched working-image test explicitly call `configure_vt18_240menu()` to select the shipped-menu compatibility options. The Python
  `vt18_240menu` compatibility integration test explicitly selects
  `cycle_model=legacy`. The optional inferred `documented_dma` 4*N-1 stall
  model remains separate; A9 does not specify that DMA cycle budget. Python's
  optional AD12 edge experiments remain outside the default fixed profile;
  exact VT18 AD12 fetch timing remains open. The duplicate `$4101.D7` /
  `$410B.D7` TSYNEN labels have no printed precedence; a sub-`$80` preload
  with both bits agreeing avoids the ambiguity.
  A9 does not specify the DWS byte-buffer prefetch phase or DMA stall count.
  The fixed profile applies a four-cycle stall per fetched DWS/PCM byte as a
  VT02-family DMC inference; sample-buffer prefetch remains simplified. Host
  audio renders against MachineBus elapsed time, and DWS/PCM sample periods
  remain stable across CPU5M transitions. The 1.789MHz base clock remains a
  fixed-profile timing assumption; exact PAL base-clock division is not
  established here.
- Fidelity work packages (evidence under `research/evidence/cvt_fidelity/`):
  `bg_pixel0_backdrop` (T1 A9 p.7/p.19, default backdrop), sprite priority
  `first-opaque` (INFERENCE, measured insensitive on the 235-title image),
  XOP1 A9 envelope polarity (T1 A9 p.43, default `xWI/15`; other XOP1 models
  are opt-in), `$8000`->`$4105` now preserves D5 only from `$4105` (T1 A9
  p.26), unbacked `$6000-$7FFF` returns open bus instead of throwing, BIT
  `#imm` `$89` (T1 A9 p.58 note 1), and the opt-in `scanline_irq_assert_dot`
  / `clock_irq_clears_on_4015_read` models.  Deliberate A9 deviations are
  listed in `research/evidence/cvt_fidelity/DEVIATIONS.md`.
- Stock-NES compatibility (`$0F7E=$A5` handshake): `$4014` now charges the
  FCEUX OAM-DMA budget. FCEUX charges two CPU cycles per transferred byte, so
  a 256-byte OAM DMA costs 512 cycles. Measured directly with a probe ROM:
  the DMA loop iteration is 526 cycles versus 14 for the same loop with a
  non-DMA store, i.e. exactly 512 stall cycles and no cycle-parity term. A9
  does not specify a DMA cycle budget, so this is an INFERENCE from the
  FCEUX reference and is gated to the custom-image handshake; the original
  240-in-1 titles keep the existing zero-stall A9 path. Before the fix Solar
  Wars' free-running `$E373` counter ran about 4.5 calls/frame too fast; with
  512 cycles the per-frame call sequence matches FCEUX exactly and both
  settle on the same final RNG state (`$17/$18/$19 = 61/99/95`), making the
  generated terrain pixel-identical at frames 100/260/800.
- This is not yet a visual/audio-complete shipped-image emulator. No
  differential boot sweep or end-to-end performance claim has been made.

## Current measured status

- Latest coherent fixes: `8dce2f6f` uses the full shipped timer preload;
  `3d9b4db1` seeds custom CHR-RAM from the captured snapshot; `55178bc1`
  covers the Cheertone header.  Punch-Out uses the fetch-order MMC2 latch
  described above (replacing the earlier timer-equivalent schedule); the
  render byte cache is bypassed for mailbox-gated MMC2 frames.
- Local validation: 23/23 tests pass in an SDL-optional build.  `main.cpp`
  is syntax-checked against SDL headers, but this host lacks
  `libsdl2-dev`, so the live SDL window/audio path could not be linked or
  measured here.  No Python reference changes and no GitLab pipeline runs.
### Reproducible benchmark harness

`cvt/bench/cvt_bench.cpp` uses the same `Machine` and `Renderer` objects as
the frontend but opens no window or audio device.  Build with
`-DCVT_BUILD_BENCH=ON` on a host with SDL2 CMake config; the target itself is
SDL-free.  Modes are `emu` (step only), `render` (step plus one software
render per completed frame), and `render_repeat` (renderer-only at the
post-warmup state).  Example:

```sh
cmake -S cvt -B cvt/build -DCMAKE_BUILD_TYPE=Release -DCVT_BUILD_BENCH=ON
cmake --build cvt/build --target cvt_bench -j8
./cvt/build/cvt_bench --rom QSS_RetroGamer_stock_rom.bin --workload static \
    --mode render --repeat 5
```

Workloads start from the native menu reset and use the known CURLY MONKEY
launch schedule:

- `menu`: no input; 300 warmup frames, 300 measured frames.
- `scroll`: enter the action list at frame 180, then four-frame DOWN pulses
  every 40 frames while the list scrolls.
- `static`: START at 180, DOWN at 243, START at 286 and START at 700 to enter
  CURLY MONKEY; 800 warmup frames, 300 idle measured frames.
- `sprites`: the same launch, then RIGHT held from frame 760 with four-frame A
  pulses every 60 frames during the 300 measured frames.

The harness reports wall time and `CLOCK_PROCESS_CPUTIME_ID` separately for
step and render, plus a deterministic state digest and final RGB frame hash.

### Measured baseline

Host: Intel i5-8265U, 8 logical CPUs, 24 GiB RAM, shared/noisy desktop load.
Numbers are medians of five runs pinned to one CPU; absolute values vary with
frequency and co-tenant load.  They are relative regression baselines, not a
hardware performance claim.  Headless and rendered runs are separate.

| workload | headless step CPU (us/frame) | rendered step CPU (us/frame) | software render CPU (ms/frame) |
|---|---:|---:|---:|
| menu | 585.4 | 744.4 | 5.08 |
| scroll | 616.7 | 683.1 | 4.72 |
| static | 722.0 | 707.5 | 5.32 |
| sprites | 710.5 | 710.5 | 5.32 |

For comparison, the pre-optimization headless medians were 662.0, 715.2,
775.2 and 718.8 us/frame respectively.  The latest combined change is the
sound-status expirable mask plus inlined `take_dma_stall()`/`take_nmi()`.
All four workload state digests and final frame hashes are identical before
and after.  The rendered path is renderer-dominated (about 4.7-5.3 ms versus
about 0.7 ms of CPU/bus/PPU stepping).

### Profiling hotspots (gprof, `-O2 -pg`)

- Headless menu: CPU step about 39%, `MachineBus::tick` 11%,
  `ProgramMemory::read` 11%, `MachineBus::read` 6%, `flash_byte` 6%,
  DMA/NMI/opcode-fetch helpers each about 6%.
- Headless static gameplay: CPU step about 24%, `MachineBus::tick` 13%,
  `MachineBus::read` and `ProgramMemory::read` about 9% each, `Ppu::tick`
  7%, DMA-stall polling 7%.
- Rendered menu/sprites: `color_for()` 36%/33%, `Renderer::render_frame`
  28%/26%, software VRAM/CHR reads and bank-offset resolution about 4% each;
  CPU/bus/PPU stepping is the remainder.

A per-scanline palette-table experiment was measured and reverted: it did not
produce a reproducible `-O3` CPU-time improvement and sometimes regressed
menu/scroll rendering.  Do not reintroduce it without new measurements.
Audio synthesis and SDL presentation costs are not measured here because the
audio device is disabled headlessly and the SDL development package is absent.

### A9 datasheet audit

The sound-status optimization (`xSC`, `3EN`, `3EL`, `$4015/$4035` status, and
`$4017` BCLK selection) was checked against A9 pp.42-46.  Continuous channels
are the ones that cannot time out; only single/non-continuous channels have a
deadline.  The optimization preserves that behavior, and all workload state
and frame hashes are unchanged.  Inlining `take_dma_stall()`/`take_nmi()` is
host-side only.

Known discrepancies not introduced by this change, retained as explicit
fixed-profile compatibility choices:

- A9 defines SPI, RS232, CON, ADC and voice registers at `$4112-$411F`;
  CVT models only the Python-used subset (`$4118` storage, `$4119` read
  flags and `$411C` CPU control) and treats the rest as open bus.
- A9 defines `$410E/$410F` I/O data registers; CVT only models them when the
  optional I/O-port model is enabled.  The shipped-menu profile leaves it off.
- A9 p.23 defines sprite attribute D7 as vertical mirror and D6 as
  horizontal mirror. `configure_vt18_240menu` now selects that A9 order;
  the historical legacy swap is no longer used by the shipped profile.
  `cvt_temporal_renderer_test` covers the flipped pattern row.
- The sprite visible-line `Y+1` offset and `$2002` D7 clear-on-read are
  Python/shipped-image inferences, not statements printed in A9.

No MAME or other VT-family behavior was used as an A9 source.

### Remaining limitations

- Renderer work still dominates the live path; a measured, reproducible
  renderer optimization is the next speed target.
- Audio and frontend costs, full shipped-image visual/audio equivalence, and
  dot-exact PPU fetch timing remain open.
- A9 p.6's EXIRQ vector table (`$FFF0-$FFF9`) is distinct from the standard
  IRQ/NMI vectors and names the RS232 timer, continuous-data, RX, TX and CPH3
  external-pad sources. The present runtime does not model those external
  peripheral sources. The scanline timer is `TIMIRQB` at `$FFF0/$FFF1`; the
  image has no valid handler there (`$FFFF`, zero RAM vectors), so the
  Punch-Out bank schedule stays an emulator-internal inference.
- Keep this section current: remove superseded local timings and pipeline
  bookkeeping when a newer measurement or finding replaces them.

## Frame capture and scripted input

- `--input-script FILE` accepts the frame-range JSON schema:
  a list of `{start, end, buttons}` ranges, or `{"events": [...]}`. `end` is
  exclusive; overlapping ranges are ORed; button names are `a`, `b`, `select`,
  `start`, `up`, `down`, `left`, `right`.
- `--capture DIR` writes 24-bit BMP frames using a dependency-free writer.
  `--capture-frames` selects exact frames, `--capture-every` selects an
  interval. A run with no selector writes `frame_final.bmp`; selective runs
  never synthesize a final frame. `--frames N` provides a deterministic stop.
- Scripted P1 input is reapplied after SDL keyboard polling so it has priority;
  P2 keyboard input is unchanged. The new parser/writer and capture tests are
  independent of SDL.
