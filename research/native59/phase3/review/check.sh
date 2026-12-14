#!/bin/sh
set -eu
cd "$(dirname "$0")/../../../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
d=research/native59
set --
for u in ksa kbwt krange kqlfc klzp; do set -- "$@" src/algo/$u/$u.c; done
for build in optimized sanitized; do
    flags="-O3"
    if [ "$build" = sanitized ]; then
        flags="-O1 -fsanitize=address,undefined -fno-sanitize-recover=all"
    fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags -Isrc/algo -I"$d" "$@" \
        "$d/compact.c" "$d/trial.c" "$d/rank.c" "$d/phase3/review/check.c" -o "$tmp/check"
    "$tmp/check"
done
