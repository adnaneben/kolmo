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
#       pjtest-seg, pjtest-seg-san  pjtest with 4 KiB segments (CLAUDE 2026-12-17, lane G)
#       pjcyc    cycles and instructions of the model stage alone (CLAUDE 2026-12-17, lane G)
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
# CLAUDE 2026-12-17 (lane G): pjm.c now uses Kolmo's thread helper (src/algo/par.c) for its segments, so the
# tests link it too. pjtest-seg and pjtest-seg-san use 4 KiB segments (-DPJM_SEG_BYTES=4096) so that every
# segment count is reached with small inputs (pjtest.c, mode segments); their streams are only readable by a
# build with the same value. pjcyc: cycles and instructions of the model stage alone (pjcyc.c).
PAR="$root/src/algo/par.c -lpthread"
SAN="-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"
cc $W -I. -I"$root/src" pjtest.c pjm.c $PAR -o "$d/pjtest"
cc $SAN -I. -I"$root/src" pjtest.c pjm.c $PAR -o "$d/pjtest-san"
cc $W -DPJM_SEG_BYTES=4096 -I. -I"$root/src" pjtest.c pjm.c $PAR -o "$d/pjtest-seg"
cc $SAN -DPJM_SEG_BYTES=4096 -I. -I"$root/src" pjtest.c pjm.c $PAR -o "$d/pjtest-seg-san"
cc $W -I. -I"$root/src" pjcyc.c pjm.c $PAR -o "$d/pjcyc"
# CLAUDE 2026-12-18 (lane Q): gentables prints pjm_tables.h (the model's constant tables, from pjm.c's
# tables_init()); test.sh step "tables" regenerates it and compares it with the committed file.
cc $W -I. -I"$root/src" gentables.c $PAR -o "$d/gentables"
echo "built: $d/pjbwt $d/pjdrive $d/pjdrive-stats $d/pjtest $d/pjtest-san $d/pjtest-seg $d/pjtest-seg-san $d/pjcyc $d/gentables"
