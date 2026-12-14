#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
d=../../../../src/algo
clang -Wall -Wextra -Werror -O2 -fobjc-arc -I"$d" -framework Foundation -framework Metal \
    check.m "$d/ksa/ksa.c" "$d/kbwt/kbwt.c" -o "$tmp/check"
"$tmp/check" --host
if [ "${DEVICE:-0}" = 1 ]; then "$tmp/check"; fi
