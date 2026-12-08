#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# FM1-xchord's standalone firmware : the release package (macOS on Apple silicon or Linux).
#   sh tools/build_fw.sh 0.1            -> build/xchord-0.1.fwsc (and build/xchord.fwsc, a copy)
# Needs: ~/.jieli/toolchain (tools/get_toolchain.sh), colima running, the AC79 SDK files the packager reads
# (default: ./sdk), a Python with Pillow for the font (default: python3).
# Docker's config on this Mac names a credential helper that is not installed: an empty one in logs/dockercfg.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
V="${1:?usage: tools/build_fw.sh VERSION (e.g. 0.1)}"
mkdir -p "$ROOT/logs/dockercfg"
[ -f "$ROOT/logs/dockercfg/config.json" ] || echo '{}' > "$ROOT/logs/dockercfg/config.json"
export DOCKER_CONFIG="$ROOT/logs/dockercfg" DOCKER_HOST="unix://$HOME/.colima/default/docker.sock"
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
export AC79_SDK="${AC79_SDK:-$PWD/sdk}"
export DYLD_LIBRARY_PATH=/opt/homebrew/lib
PY="${PYTHON:-python3}"
cd "$ROOT"
"$PY" tools/build.py --release "$V"
cp "build/xchord-$V.fwsc" build/xchord.fwsc
echo "built: build/xchord-$V.fwsc"
