#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Linux replay of check.c, including the blocking pipe cases, optimized and
# with ASan+UBSan, against a build root of pinned main 8e2d1502.
#
# Committed as a script only. It has NOT been run from this commit: the
# author had no Linux host. check.py remains the Apple replay; this script
# needs no Rust, Python binding or dynamic library.
#
#   sh research/native59/phase4cdef/compatibility/linux.sh MAIN_ROOT OUT
#
# MAIN_ROOT holds `git archive 8e2d1502 src Makefile experimental.mk`.
# OUT receives recovery-linux.tsv (check.c rows per build and fixture) and
# pipes-linux.tsv (one row per passed pipe case).
set -eu
[ "$#" = 2 ] || { echo "usage: linux.sh MAIN_ROOT OUT" >&2; exit 2; }
[ "$(uname -s)" = Linux ] || { echo "linux.sh: Linux only; use check.py on Apple" >&2; exit 2; }
here=$(CDPATH='' cd "$(dirname "$0")" && pwd -P)
root=$(git -C "$here" rev-parse --show-toplevel)
pin=8e2d15029a09eebb9060f473a774c944774304c8
main=$(CDPATH='' cd "$1" && pwd -P)
mkdir -p "$2"
out=$(CDPATH='' cd "$2" && pwd -P)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# The build root must be exactly the pinned tree.
git -C "$root" ls-tree -r "$pin" -- src Makefile experimental.mk > "$tmp/tree"
while read -r mode type blob name; do
    [ "$(git hash-object "$main/$name")" = "$blob" ] || { echo "linux.sh: $name differs from $pin" >&2; exit 1; }
done < "$tmp/tree"

nice -n 19 make -C "$main" -j2 CC="${CC:-cc}" build/libkolmo.a build/libkolmoarch.a
cc=${CC:-cc}
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -I "$main/src" "$here/check.c" \
    "$main/build/libkolmo.a" -lpthread -lm -o "$tmp/check"
san="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -ffp-contract=off"
"$cc" -std=c11 $san -Wall -Wextra -I "$main/src" "$here/check.c" "$main/src/kolmo.c" \
    "$main/build/libkolmoarch.a" -lpthread -lm -o "$tmp/check-san"

# Reconstructed originals, from the same generator as check.py.
python3 -B -c 'import sys; sys.path.insert(0, sys.argv[1]); import check
for i, raw in enumerate(check.originals(), 1): open("%s/t%d" % (sys.argv[2], i), "wb").write(raw)' "$here" "$tmp"

printf 'case\tbuild\tT\tdeclared\tquery_lines\tquery_bytes\n' > "$out/recovery-linux.tsv"
printf 'case\tbuild\tT\tframe_bytes\toutput_bytes\tresult\n' > "$out/pipes-linux.tsv"
# LeakSanitizer cannot run under ptrace on some hosts; leaks are not checked.
ASAN_OPTIONS=detect_leaks=0
export ASAN_OPTIONS
for i in 1 2; do
    for build in check check-san; do
        "$tmp/$build" "$root/fuzz/corpus/srbframe/t$i.9e.kolmo" "$tmp/t$i" \
            > "$tmp/rows" 2> "$tmp/pipes"
        sed "s/^/t$i\t$build\t/" "$tmp/rows" >> "$out/recovery-linux.tsv"
        sed -n "s/^pipes\t/t$i\t$build\t/p" "$tmp/pipes" >> "$out/pipes-linux.tsv"
    done
done
# Both builds must agree. Each of the four runs (2 fixtures x 2 builds)
# passes 3 fixture and 6 generated-frame pipe cases: 36 rows in all.
rows=$(awk -F '\t' 'NR>1 {print $1, $3, $4, $5, $6}' "$out/recovery-linux.tsv" | sort | uniq -c | awk '$1 != 2' | wc -l)
[ "$rows" -eq 0 ] || { echo "linux.sh: optimized and sanitizer rows differ" >&2; exit 1; }
passes=$(awk -F '\t' 'NR>1 && $6 == "pass"' "$out/pipes-linux.tsv" | wc -l)
[ "$passes" -eq 36 ] || { echo "linux.sh: $passes of 36 pipe cases passed" >&2; exit 1; }
cat "$out/recovery-linux.tsv" "$out/pipes-linux.tsv"
