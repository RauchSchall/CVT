# VT18 custom ROM production tree

This repository now contains the production VT18 custom-ROM image, its source
ROMs, and the minimal toolchain for building and testing boot-art derivatives.

## Production image

`custom_rom/np_final_castlevania.bin` is the current base image:

```text
sha256 9d158b3672eda24a9ddcb4740481b664c1483edbde038aab0d002e140325bccd
```

Derivative outputs live in `custom_rom/bin/`. Source `.nes` ROMs used by the
project live in `custom_rom/roms/`.

## Build a boot-art derivative

```sh
python3 tools/custom_nes/build_boot_variant.py \
  --base custom_rom/np_final_castlevania.bin \
  --png custom_rom/bin/marie.png \
  --out custom_rom/bin/marie.bin
```

The builder may change only the boot-art group: band atlases, boot RLE,
palettes, and the boot mode byte. It refuses any change to the loader, menu,
game payloads, template page, or reset vector.

## Verify

```sh
python3 tools/custom_nes/verify_flash.py custom_rom/bin/marie.bin
python3 tools/custom_nes/verify_flash.py custom_rom/bin/marie.bin readback.bin
```

A readback comparison reports byte-for-byte mismatches. If a stock reference is
not present, the optional stock-delta report is skipped and the readback check
still works.

## Test the emulator

```sh
./run_tests.sh
```

The CVT test suite is self-contained. Run an image directly with:

```sh
cvt/build/cvt custom_rom/np_final_castlevania.bin
```

The headless survey tool is `cvt/build/cvt_survey`.

## Repository layout

- `custom_rom/np_final_castlevania.bin` - production base image.
- `custom_rom/bin/` - derivative binaries and boot-art PNGs.
- `custom_rom/roms/` - source NES ROMs.
- `tools/custom_nes/` - boot-variant builder and image verifier.
- `cvt/` - fixed VT18 emulator and self-contained CTest suite.
- `docs/` - architecture, hardware, build and test documentation.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Hardware facts](docs/HARDWARE_FACTS.md)
- [Playing and testing](docs/PLAYING.md)
- [Test sheet](docs/np_final_test_sheet.md)
- [Image recipes](docs/np_final_recipes_2026-12-17.md)
- [CVT port ledger](docs/PORTING.md)
