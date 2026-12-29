# Convenience wrapper around the CMake build.  Run from cvt/ with:
#   make            # build cvt
#   make test       # build and run the CTest suite
#   make bench      # build the SDL-free benchmark harness
#   make run ROM=../QSS_RetroGamer_stock_rom.bin
#   make clean
#
# Override BUILD_DIR, BUILD_TYPE, JOBS or CMAKE_ARGS as needed.

BUILD_DIR ?= build
BUILD_TYPE ?= Release
JOBS ?= $(shell nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
CMAKE ?= cmake
CMAKE_ARGS ?=
ROM ?= ../QSS_RetroGamer_stock_rom.bin
ARGS ?=
BIN := $(BUILD_DIR)/cvt
BENCH := $(BUILD_DIR)/cvt_bench

.PHONY: all configure build test bench run clean distclean

all: build

configure:
	$(CMAKE) -S . -B "$(BUILD_DIR)" -DCMAKE_BUILD_TYPE="$(BUILD_TYPE)" \
		-DBUILD_TESTING=ON $(CMAKE_ARGS)

build: configure
	$(CMAKE) --build "$(BUILD_DIR)" --parallel "$(JOBS)"

test: build
	ctest --test-dir "$(BUILD_DIR)" --output-on-failure

bench:
	$(CMAKE) -S . -B "$(BUILD_DIR)" -DCMAKE_BUILD_TYPE="$(BUILD_TYPE)" \
		-DCVT_BUILD_BENCH=ON $(CMAKE_ARGS)
	$(CMAKE) --build "$(BUILD_DIR)" --target cvt_bench --parallel "$(JOBS)"

run: build
	"$(BIN)" "$(ROM)" $(ARGS)

clean:
	rm -rf -- "$(BUILD_DIR)"

distclean: clean
