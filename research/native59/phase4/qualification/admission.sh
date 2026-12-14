#!/bin/sh
# Use the actual header rounding functions from pinned Kolmo main.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
git show 8e2d15029a09eebb9060f473a774c944774304c8:src/core/memory.c > "$tmp/memory.c"
sed -n '/^static const uint32_t kmem_steps/,/^}/p' "$tmp/memory.c" > "$tmp/main-memory.h"
python3 qualification/idle.py sh build.sh "$tmp/check" qualification/admission.c -I"$tmp" -O1 -fsanitize=undefined -fno-sanitize-recover=all
python3 qualification/idle.py "$tmp/check"
