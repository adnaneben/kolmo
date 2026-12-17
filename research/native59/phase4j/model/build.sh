#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# build.sh: build the PJM model probe and its tools into build/p4j-model/ at the repository root.
#
# WHAT: pjbwt    block-sorted strings of a file (Codex's phase4b sorter, compiled from its sealed folder, unmodified)
#       pjdrive  per-file size and instruction counts of the model stage alone
#       pjtest   round trip, seeded inputs, damaged streams (normal build)
#       pjtest-san  the same with AddressSanitizer and UndefinedBehaviorSanitizer
#       pjdrive-stats  pjdrive with -DPJ_STATS: the encoder prints coded bytes per decision class on stderr
# WHO:  Claude, 2026-12-17, lane D of the native codec performance programme. New file.
# No derived file (BRIEF rule 3) is compiled or read: only pjm.c, the tools here, phase4b/sort.c, phase4b/inverse.c
# (for pjbwt's optional self-check) and src/algo/par.c.
#
# Usage: sh research/native59/phase4j/model/build.sh        (from anywhere; at most one compiler at a time)
set -eu
cd "$(dirname "$0")"
root=../../../..
d="$root/build/p4j-model"
p4b=../../phase4b
mkdir -p "$d"
W="-std=c11 -O3 -Wall -Wextra -Werror"
SORT="$p4b/sort.c $root/src/algo/par.c"
cc $W -I. -I"$p4b" -I"$root/src" pjbwt.c $SORT "$p4b/inverse.c" -lpthread -o "$d/pjbwt"
cc $W -I. -I"$p4b" -I"$root/src" pjdrive.c pjm.c $SORT -lpthread -o "$d/pjdrive"
cc $W -DPJ_STATS -I. -I"$p4b" -I"$root/src" pjdrive.c pjm.c $SORT -lpthread -lm -o "$d/pjdrive-stats"
cc $W -I. pjtest.c pjm.c -o "$d/pjtest"
cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined \
   -fno-omit-frame-pointer -I. pjtest.c pjm.c -o "$d/pjtest-san"
echo "built: $d/pjbwt $d/pjdrive $d/pjdrive-stats $d/pjtest $d/pjtest-san"
