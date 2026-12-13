#!/usr/bin/env bash
# Builds the C++ engine and the unit tests with a normal C++17 compiler.
set -euo pipefail

cd "$(dirname "$0")/.."

CXX=${CXX:-g++}
FLAGS=(-std=c++17 -O2 -Wall -Wextra)
SOURCES=(
  src/cache/CacheSimulator.cpp
  src/cache/Json.cpp
  src/api/CacheApi.cpp
)

mkdir -p build

"$CXX" "${FLAGS[@]}" "${SOURCES[@]}" src/cli/main.cpp -o build/cache_simulator
echo "Wrote build/cache_simulator"

"$CXX" "${FLAGS[@]}" "${SOURCES[@]}" tests/test_cache.cpp -o build/test_cache
echo "Wrote build/test_cache"
