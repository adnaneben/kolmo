#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d "$PWD/tmp.XXXXXXXX")
trap 'rm -rf "$d"' EXIT
idle() {
  tail -1 "${REVIEW:?set REVIEW to the review directory}/evidence/quiet-window.log" | grep -q ' end ' ||
    { echo "Exclusive queue active or unknown" >&2; exit 2; }
}
for build in opt san; do
    flags=-O3
    if [ "$build" = san ]; then
        flags="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
    fi
    idle
    cc -I../../../../src/algo -std=c11 -Wall -Wextra -Werror $flags test.c copies.c ../../phase3/filters.c -o "$d/check"
    idle
    "$d/check" > "$d/$build"
done
cmp "$d/opt" "$d/san"
cat "$d/opt"
