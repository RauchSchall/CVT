# CVT VT18 emulator and custom ROM tools

This repository contains the CVT VT18 emulator source, custom-ROM build tools,
and the GB flash programmer hardware sources. ROM images, boot artwork, and
generated build products are intentionally not published.

## Build and run the emulator

Ubuntu/Debian dependencies:

```sh
sudo apt install cmake g++ libsdl2-dev
```

From the repository root:

```sh
cmake -S cvt -B cvt/build -DCMAKE_BUILD_TYPE=Release
cmake --build cvt/build -j8
```

Run any 16 MiB VT18 flash image:

```sh
./cvt/build/cvt /path/to/your-rom.bin
```

SDL opens the video window and audio device when available. Player 1 uses
Z/X, Space/Enter and the arrow keys; Player 2 uses G/H, T/Y and I/K/J/L.
Escape closes the window.

Useful options:

```sh
--no-audio
--frames 600
--capture screenshots
--wav output.wav
--input-script script.json
```

## Tests

```sh
./run_tests.sh
```

The CVT test suite is self-contained and needs no ROM image or research data.

## Custom ROM tools

`tools/custom_nes/` contains the boot-art builder and image verifier. Point the
tools at your own `custom_rom` files; no binaries or PNG artwork are included.

```sh
python3 tools/custom_nes/build_boot_variant.py \
  --base /path/to/base.bin \
  --png /path/to/art.png \
  --out /path/to/variant.bin
```

## Repository layout

- `cvt/` - fixed VT18 emulator and self-contained CTest suite.
- `tools/custom_nes/` - boot-art builder and image verifier.
- `flash/` - GB flash programmer sources, KiCad design, Gerbers and production files.
- `docs/` - hardware PDFs and images (no Markdown files).

## Documentation

- `README.md` - this overview.
- `cvt/README.md` - emulator build, invocation and test instructions.
- `flash/README.md` - GB flash programming history and hardware notes.
