#!/usr/bin/env bash
# Builds the engine to WebAssembly for the dashboard.
# Needs Emscripten: https://emscripten.org/docs/getting_started/downloads.html
set -euo pipefail

cd "$(dirname "$0")/.."

if ! command -v em++ >/dev/null 2>&1; then
  echo "error: em++ was not found on PATH." >&2
  echo "Install Emscripten and run 'source ./emsdk_env.sh' first." >&2
  exit 1
fi

mkdir -p web/wasm

em++ -std=c++17 -O3 --bind \
  src/bindings/WasmBindings.cpp \
  src/cache/CacheSimulator.cpp \
  src/cache/Json.cpp \
  src/api/CacheApi.cpp \
  -o web/wasm/cache.js \
  -sMODULARIZE=1 \
  -sEXPORT_NAME=createCacheModule \
  -sENVIRONMENT=web \
  -sALLOW_MEMORY_GROWTH=1

echo "Wrote web/wasm/cache.js and web/wasm/cache.wasm"
