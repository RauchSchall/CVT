# Running CVT

Build the native C++ emulator from the repository root:

```sh
cmake -S cvt -B cvt/build -DCMAKE_BUILD_TYPE=Release
cmake --build cvt/build -j
```

Run the reference image or a custom image on the same fixed model:

```sh
./cvt/build/cvt QSS_RetroGamer_stock_rom.bin
./cvt/build/cvt custom_rom/custom_16mb.bin
```

The frontend maps player 1 to Z/X, Space/Enter, and the arrow keys. Escape
closes the window. See [the CVT README](../cvt/README.md) for scripted input,
frame capture, and test commands.
