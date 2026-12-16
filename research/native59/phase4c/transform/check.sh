#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Since 2026-12-16 each step runs under the shared slot-and-log guard
# (../../devguard/devguard.py, finding B155-1). The earlier inline check only
# refused when the last log line contained " start " and ran when no log
# existed. checks.csv in this directory was produced with that earlier check.
guard=$(pwd -P)/../../devguard/devguard.py
run() {
    python3 -B "$guard" nice -n 19 "$@"
}
root=../../../..
for mode in release sanitized; do
    if [ "$mode" = release ]; then
        flags="-O3"
    else
        flags="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
    fi
    run "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags \
       -I"$root/src" -I"$root/tests/independence" inverse.c forward.c "${TEST:-test}".c \
       ../../phase4b/sort.c ../../phase4b/inverse.c "$root/src/algo/par.c" \
       "$root/tests/independence/oracle.c" -lpthread -o "$tmp/test"
    run "$tmp/test" > "$tmp/$mode.csv"
done
cmp "$tmp/release.csv" "$tmp/sanitized.csv"
cat "$tmp/release.csv"
