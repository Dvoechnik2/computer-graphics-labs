#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
lab1_executable="$LAB1_BUILD_DIR/cg_lab1"
if [[ "$(uname -s)" == Darwin ]]; then lab1_executable="$LAB1_BUILD_DIR/cg_lab1.app/Contents/MacOS/cg_lab1"; fi
# Если программа ещё не собрана, сначала выполняем сборку.
if [[ ! -x "$lab1_executable" ]]; then "$LAB1_ROOT/scripts/build.sh"; fi
exec "$lab1_executable"
