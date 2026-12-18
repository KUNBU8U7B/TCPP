#!/usr/bin/env bash
# build.sh — membangun tcpp dari sumber (tanpa cmake, tanpa library luar).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
CXX="${CXX:-clang++}"

echo "membangun dengan: $CXX"
"$CXX" -std=c++20 -O2 -Wall -Wextra -I"$ROOT/include" \
    "$ROOT/src/main.cpp" \
    "$ROOT/src/lexer.cpp" \
    "$ROOT/src/config.cpp" \
    "$ROOT/src/rules.cpp" \
    "$ROOT/src/report.cpp" \
    -o "$ROOT/tcpp"

echo "selesai: $ROOT/tcpp"