#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Per-function size changes along lane R7's stage binaries
# (p4j-r6fix -> s1 (+GT) -> s2 (+DW) -> s3 (+DR) -> p4j-r7 (+EN)), and the 16 KiB pages each side's functions cover.
#   sh probes-r7c/fnstages.sh [EXTRA_BIN...]  -> stdout
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")" && pwd -P)
f() { echo "== $1 -> $2"; python3 -I "$H/fnsize.py" sizes "$B/$1" "$B/$2"; }
f p4j-r6fix p4j-r7-s1
f p4j-r7-s1 p4j-r7-s2
f p4j-r7-s2 p4j-r7-s3
f p4j-r7-s3 p4j-r7
f p4j-r6fix p4j-r7
for b in p4j-r6fix p4j-r7-s1 p4j-r7-s2 p4j-r7-s3 p4j-r7 "$@"; do
    case $b in /*) p=$b ;; *) p=$B/$b ;; esac
    echo "== pages $b"; python3 -I "$H/fnsize.py" pages "$p" enc; python3 -I "$H/fnsize.py" pages "$p" dec
done
