# CVT - native C++ VT18 emulator

CVT is the fixed `vt18-240` board emulator used to run production and
derivative VT18 images.

## Build

```sh
# Ubuntu/Debian build dependency: libsdl2-dev
cmake -S cvt -B cvt/build -DCMAKE_BUILD_TYPE=Release
cmake --build cvt/build -j8
ctest --test-dir cvt/build --output-on-failure
```

Or use the repository test wrapper:

```sh
./run_tests.sh
```

## Invocation

From the repository root:

```sh
./cvt/build/cvt /path/to/your-rom.bin
./cvt/build/cvt /path/to/your-rom.bin --frames 600
```

The positional input is a 16 MiB VT18 flash image. SDL2 opens a 256x240 game
window and audio device independently when available; a missing device is
skipped without preventing use of the other frontend.

Player 1 uses Z/X, Space/Enter and the arrow keys. Player 2 uses G/H, T/Y and
I/K/J/L. Escape closes the window.

Automation options:

- `--input-script FILE` loads frame-range JSON such as
  `[{"start":100,"end":104,"buttons":["start"]}]`.
- `--capture DIR` writes BMP frames.
- `--capture-frames LIST` selects exact frame numbers.
- `--capture-every N` selects a fixed interval.
- `--frames N` stops after N frames.
- `--volume PERCENT` sets the output level from 0 to 400 percent.
- `--trace FILE` writes an optional JSON instruction trace.

Diagnostic profiles, probes, debug overlays and analysis modes are out of
scope.

## Test baseline

The CTest suite covers the CPU, bus, PPU, renderer, timers, audio, DMA, flash
device, input scripts, frame capture and the environment envelope. The suite is
self-contained and needs no stock image or research data.

The public repository keeps only this build/test README for CVT; the full
research notes and architecture files are not part of the publication.
