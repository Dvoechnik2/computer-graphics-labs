#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
# CMake загружает библиотеки, компилирует шейдеры и собирает программу.
cmake -S "$LAB1_ROOT" -B "$LAB1_BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug
cmake --build "$LAB1_BUILD_DIR" --parallel 4
