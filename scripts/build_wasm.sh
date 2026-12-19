#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mkdir -p "$ROOT/web-simulator"

CC_BIN="${CXX_WASM:-python-zig c++}"

$CC_BIN --target=wasm32-wasi -std=c++17 -O2 -fno-exceptions -fno-rtti \
  -DKINETIC_NO_HEAP -Wall -Wextra -Wpedantic -Werror \
  -mexec-model=reactor \
  -I"$ROOT/core/include" -I"$ROOT/hal/include" \
  -Wl,--export-memory \
  -o "$ROOT/web-simulator/kinetic.wasm" \
  "$ROOT"/core/src/*.cpp \
  "$ROOT/targets/wasm/wasm_bridge.cpp"

ls -lh "$ROOT/web-simulator/kinetic.wasm"
