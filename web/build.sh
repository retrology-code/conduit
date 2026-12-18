#!/bin/sh
# Build conduit.wasm from the C core with plain clang + wasm-ld (no Emscripten). MIT licence.
set -e
cd "$(dirname "$0")"
CLANG=${CLANG:-/opt/homebrew/opt/llvm/bin/clang}
"$CLANG" --target=wasm32 -O3 -flto -nostdlib -ffreestanding -fno-builtin-malloc -Ilibc \
  -Wl,--no-entry -Wl,--lto-O3 -Wl,--strip-all -Wl,--initial-memory=4194304 \
  -o conduit.wasm conduit_web.c libc/libc.c ../core/engine.c ../core/geometry.c ../core/scene.c
ls -l conduit.wasm
