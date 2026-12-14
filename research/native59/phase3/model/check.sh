#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for build in opt san; do
    flags='-O3'
    if [ "$build" = san ]; then
        flags='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'
    fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags model.c test.c -o "$d/model"
    "$d/model" "$@" > "$d/$build"
done
cmp "$d/opt" "$d/san"
cat "$d/opt"
