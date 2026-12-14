#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
guard() {
    for log in "$HOME"/Kolmo-Reviews/review-*/evidence/quiet-window.log; do
        if [ -f "$log" ] && tail -1 "$log" | grep -q ' start '; then
            echo "Exclusive queue active. Pausing checks." >&2
            exit 75
        fi
    done
}
root=../../../..
for mode in release sanitized; do
    if [ "$mode" = release ]; then
        flags="-O3"
    else
        flags="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
    fi
    guard
    nice -n 19 "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags \
       -I"$root/src" -I"$root/tests/independence" inverse.c forward.c "${TEST:-test}".c \
       ../../phase4b/sort.c ../../phase4b/inverse.c "$root/src/algo/par.c" \
       "$root/tests/independence/oracle.c" -lpthread -o "$tmp/test"
    guard
    nice -n 19 "$tmp/test" > "$tmp/$mode.csv"
done
cmp "$tmp/release.csv" "$tmp/sanitized.csv"
cat "$tmp/release.csv"
