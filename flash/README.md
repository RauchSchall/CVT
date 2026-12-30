# CVT: a VT18 emulator and custom ROM tools
 
CVT is an emulator for the VT18, a NES-on-a-chip system-on-chip from V.R.T that powers budget handhelds such as the QSS Retrogamer (240 games, sold by ACTION). This repository also holds the tools I used to build custom firmware images for that handheld, and the sources of the Raspberry Pi flash programmer I built to read and rewrite its flash chip.
 
The story behind the project, including the dead ends, is told on my blog: [Rauch Schall’s blog](https://rauchschall.github.io/Blog/).
 
No game ROMs, firmware images, boot artwork or generated build products are published here. To use CVT you need the flash image of your own unit. The programmer in `flash/` is one way to get it.
 
## What is in this repository
 
| Path | Contents |
| --- | --- |
| `cvt/` | The CVT emulator (C++20, SDL2) and its self-contained CTest suite |
| `tools/custom_nes/` | Boot-art builder and image verifier for custom ROMs |
| `flash/` | Flash programmer: sources, KiCad design, Gerbers and production files |
| `docs/` | Hardware reference material (datasheets and other PDFs) and images |
| `run_tests.sh` | Builds CVT and runs the tests |
 
## Build and run the emulator
 
CVT builds on Ubuntu and Debian. It needs CMake, a C++20 compiler and SDL2:
 
```sh
sudo apt install cmake g++ libsdl2-dev
```
 
From the repository root, configure and build:
 
```sh
cmake -S cvt -B cvt/build -DCMAKE_BUILD_TYPE=Release
cmake --build cvt/build --parallel
```
 
Run it on a 16 MiB VT18 flash image:
 
```sh
./cvt/build/cvt /path/to/your-flash-image.bin
```
 
CVT models one fixed board, `vt18-240`: the VT18 PCB of the QSS Retrogamer with its 16 MiB flash. There are no hardware profiles and no per-title switches, so the same model runs the original 240-game image and custom images.
 
SDL2 opens a 256x240 video window and an audio device. If one of them is unavailable, the other still works. Player 1 uses Z/X, Space/Enter and the arrow keys. Player 2 uses G/H, T/Y and I/K/J/L. Escape closes the window.
 
### Options
 
| Option | Effect |
| --- | --- |
| `--frames N` | Stop after N frames, which makes capture and input runs deterministic |
| `--no-audio` | Do not open an audio device |
| `--volume PERCENT` | Output level from 0 to 400 percent (default 100) |
| `--wav FILE` | Write the audio to a 44.1 kHz stereo 16-bit WAV file |
| `--capture DIR` | Write BMP frames into DIR (only the final frame unless a selector is given) |
| `--capture-frames LIST` | With `--capture`: comma-separated frame numbers to save |
| `--capture-every N` | With `--capture`: save every Nth frame |
| `--input-script FILE` | Play controller input from a frame-indexed JSON file |
| `--trace FILE` | Write a JSON execution trace |
| `--xresinip VALUE` | Reset-vector strap, 0 or 1 (default 0, see below) |
 
For example, to run 600 frames with scripted input and save a screenshot every 60 frames:
 
```sh
./cvt/build/cvt /path/to/your-flash-image.bin --frames 600 \
    --input-script script.json --capture frames --capture-every 60
```
 
An input script is a JSON list of frame ranges. Ranges are end-exclusive, overlapping ranges are ORed, and scripted player 1 input takes priority over the keyboard (player 2 stays on the keyboard):
 
```json
[{"start": 100, "end": 104, "buttons": ["start"]}]
```
 
Running `cvt` without arguments prints the full option list. The extra options marked as gate or oracle options are only used to validate the model and are not needed for normal use.
 
### The two reset vectors (XRESINIP)
 
The VT18 chooses one of two program reset vectors with its XRESINIP pin:
 
- `--xresinip 0` (the default) uses the reset vector at 0x07FFFC. This is the path with scrambled opcodes (bits 4 and 5 of every fetched opcode are swapped), and it boots the stock menu.
- `--xresinip 1` uses the reset vector at 0x17FFFC. This is plain 65C02 code, and in the stock image it boots straight into a single game (Fairy’s Treasure).
 
The blog explains how both paths were found.
 
## Tests
 
```sh
./run_tests.sh
```
 
The script builds CVT in Release mode in `cvt/build` and runs CTest, passing any extra arguments on to `ctest`. The test suite is self-contained and needs no ROM image or research data.
 
## Custom ROM tools
 
`tools/custom_nes/` contains the boot-art builder and the image verifier. The builder replaces the boot picture of an existing custom image and refuses to write its output if anything other than the boot-art regions changed:
 
```sh
python3 tools/custom_nes/build_boot_variant.py \
    --base /path/to/base.bin \
    --png /path/to/art.png \
    --out /path/to/variant.bin
```
 
The base must be an already built custom firmware image. No images and no PNG artwork are included, so you need to supply your own.
 
## Flash programmer
 
`flash/` holds everything for the Raspberry Pi hat that reads and writes the handheld’s 16 MiB parallel NOR flash (a Spansion S29GL128N in my unit): the C sources, the KiCad design, Gerbers and production files. The flash chip is soldered to the board, so it has to be removed to be read or programmed. A fine-pitch chip tolerates this only a limited number of times, which is why CVT exists. The history and hardware notes are in [`flash/README.md`](flash/README.md).
 
## Status and limits
 
CVT is a model of one board, checked against the 240-game reference image. It is not cycle-exact. Known gaps include dot-exact PPU fetch timing and some less common mapper variants. Where the datasheet does not specify a behavior, CVT uses documented inferences and marks them as such.
 
## Documentation
 
- [`cvt/README.md`](cvt/README.md): emulator build, invocation, port status and tests
- [`flash/README.md`](flash/README.md): flash programming history and hardware notes
- [Blog](https://rauchschall.github.io/Blog/): the full story of the reverse-engineering project
 
