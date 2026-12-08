#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# FM1-xchord's host tests (the core and the app): sh tests/run_tests.sh
# (the firmware in fm1-emu: python3 -I tests/emu_test.py after sh tools/build_fw.sh X.Y)
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$ROOT/build"
cc -std=c99 -Wall -Wextra -Werror -O1 -I"$ROOT/core" "$ROOT/core/xchord.c" "$ROOT/core/xc_app.c" "$ROOT/core/xc_synth.c" \
    "$ROOT/tests/core_test.c" -o "$ROOT/build/core_test"
"$ROOT/build/core_test"
