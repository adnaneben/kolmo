#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for build in sanitized optimized; do
    flags="-O3"
    if [ "$build" = sanitized ]; then
        flags="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
    fi
    set --
    for unit in ksa kbwt krange klzp kqlfc; do
        dir=src/algo/$unit
        "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags "$dir/$unit.c" "$dir/test.c" -o "$out/$unit"
        "$out/$unit"
        set -- "$@" "$dir/$unit.c"
    done
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags -Isrc/algo "$@" research/native59/combine.c -o "$out/check"
    "$out/check" > "$out/$build"
done
cmp "$out/sanitized" "$out/optimized"
cat "$out/optimized"
