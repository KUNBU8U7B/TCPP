#!/usr/bin/env bash
# build.sh — membangun tcpp dari sumber (tanpa cmake, tanpa library luar).
# Compiler dipilih otomatis: $CXX → clang++ → g++ → c++.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"

if [ -n "${CXX:-}" ]; then
    CXX_BIN="$CXX"
elif command -v clang++ >/dev/null 2>&1; then
    CXX_BIN="clang++"
elif command -v g++ >/dev/null 2>&1; then
    CXX_BIN="g++"
elif command -v c++ >/dev/null 2>&1; then
    CXX_BIN="c++"
else
    echo "galat: tidak ada compiler C++ (butuh clang++, g++, atau c++)" >&2
    exit 1
fi

echo "membangun dengan: $CXX_BIN"
"$CXX_BIN" -std=c++20 -O2 -Wall -Wextra -I"$ROOT/include" \
    "$ROOT/src/main.cpp" \
    "$ROOT/src/lexer.cpp" \
    "$ROOT/src/config.cpp" \
    "$ROOT/src/rules.cpp" \
    "$ROOT/src/report.cpp" \
    -o "$ROOT/tcpp"

echo "selesai: $ROOT/tcpp"