#!/bin/sh
set -eu
cd "$(dirname "$0")"
build_dir="cvt/build"
cmake -S cvt -B "$build_dir" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build_dir" --parallel
exec ctest --test-dir "$build_dir" --output-on-failure "$@"
