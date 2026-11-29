#!/usr/bin/env bash
# GhostPixel - build the C++ core as WebAssembly for the website.
#
# Output: web/wasm/ghostpixel.wasm
#
# Needs clang with the wasm32-wasi target. On Ubuntu / Debian:
#   sudo apt install clang lld wasi-libc libc++-dev-wasm32 libc++abi-dev-wasm32 libclang-rt-dev-wasm32
# (versioned names such as libc++-18-dev-wasm32 work too).
#
# Any WASI SDK also works: set WASI_SYSROOT to its share/wasi-sysroot folder.

set -euo pipefail
cd "$(dirname "$0")/.."

CXX="${CXX:-clang++}"
SYSROOT="${WASI_SYSROOT:-/usr}"
OUT="web/wasm/ghostpixel.wasm"
mkdir -p web/wasm

"$CXX" --target=wasm32-wasi --sysroot="$SYSROOT" \
  -std=c++17 -O2 -fno-exceptions -Wall -Wextra -DGHOSTPIXEL_NO_FILES \
  -mexec-model=reactor -Wl,--no-entry -Wl,--strip-all \
  src/bmp.cpp src/cipher.cpp src/stego.cpp src/detect.cpp \
  wasm/ghostpixel_wasm.cpp wasm/runtime_shim.cpp \
  -o "$OUT"

echo "Built $OUT ($(wc -c < "$OUT") bytes)"
