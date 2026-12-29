# CVT architecture

CVT is the only emulator in this repository. It implements the fixed
`vt18-240` board model used by the 240-game reference image and custom ROMs.
The model has no profile selection, hidden environment switches, or
per-title behavior.

## Runtime layers

- `cvt/src/cpu6502.*` executes the VT18 CPU instruction set and reports
  unsupported opcodes as faults.
- `cvt/src/machine_bus.*` implements CPU memory, VT18 banking, timers, DMA,
  interrupt sources, controller ports, and diagnostic-only exercised-feature
  counters.
- `cvt/src/ppu.*` models PPU registers, video memory, status, and scanline
  timing.
- `cvt/src/renderer.*` renders a frame from captured PPU, palette, OAM,
  banking, scroll, and video-memory history.
- `cvt/src/main.cpp` provides the interactive SDL frontend. The headless
  native survey tool is `cvt/bench/gameplay_survey.cpp`.

## Evidence and regression

The fixed model decisions and their evidence labels are in
[`docs/FROZEN_MODEL.md`](docs/FROZEN_MODEL.md). The reference image's
per-title baseline and six-capture digest live under
`research/evidence/frozen_model/baseline/`. CTest is the supported test path:

```sh
cmake -S cvt -B cvt/build -DCMAKE_BUILD_TYPE=Release
cmake --build cvt/build -j
ctest --test-dir cvt/build --output-on-failure
```

Historical Python implementation notes are retained in the archive and do
not participate in builds, tests, or runtime behavior.
