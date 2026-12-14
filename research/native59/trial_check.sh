#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
set --
for u in ksa kbwt klzp kqlfc krange; do set -- "$@" src/algo/$u/$u.c; done
for build in sanitized optimized scalar; do
    case $build in
        sanitized) flags="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all";;
        optimized) flags="-O3";;
        scalar) flags="-O3 -DKLZP_NO_SIMD -DN59_FORCE_WIDE";;
    esac
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Isrc/algo $flags "$@" \
        research/native59/compact.c research/native59/rank.c research/native59/trial.c research/native59/trial_test.c -o "$tmp/test"
    "$tmp/test" > "$tmp/$build"
done
cmp "$tmp/sanitized" "$tmp/optimized"
cmp "$tmp/scalar" "$tmp/optimized"
cat "$tmp/optimized"
