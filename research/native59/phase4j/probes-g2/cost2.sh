#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file. Instructions of the guard alone, per file: probes-g2/guard2.c runs it twice per
# file (inside j_enc_split() for lite, and once more for its own line) when lane L gives one block, so the guard's
# count is (guard2 - guard2 with G2_BASE=1) / 2, from /usr/bin/time -l. (The configurations K/W/S of lanes/G2.md
# section "cost" were measured with this script while frame.c took them from -D flags; they are frozen now.)
#   sh probes-g2/cost2.sh GUARD2 FILE...
set -eu
g=$1; shift
for f in "$@"; do
    a=$(/usr/bin/time -l "$g" "$f" 2>&1 >/dev/null | awk '/instructions retired/{print $1}')
    z=$(G2_BASE=1 /usr/bin/time -l "$g" "$f" 2>&1 >/dev/null | awk '/instructions retired/{print $1}')
    echo "$(basename "$f") guard_instructions $(( (a - z) / 2 ))"
done
