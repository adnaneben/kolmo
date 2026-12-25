#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code. Integration helper: build the bench command line of one source
# tree with build.sh cli's native line (-O3 -mcpu=native -ffp-contract=off, default policy B4_PJM_MIX), so that the
# stage binaries of the stacking tables are built exactly as bench/bin/p4j-r6fix was.
#   sh probes-r7/mkstage.sh COMMIT NAME            tree of COMMIT -> bench/bin/p4j-NAME (+ .sha256)
#   sh probes-r7/mkstage.sh dwdr NAME              p4j-r6fix's tree with lane DW's inverse.c and lane DR's model/pjm.c
#                                                  (the decoder stack "DW + DR" without GT; DA changed no code)
# Refuses to build while an official timing runs (quiet-window.log's last line has no " end ").
set -eu
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
BIN=${BIN_OUT:-$V/native-perf-20261217/bench/bin}   # BIN_OUT: another output folder (checks)
WRAP=$V/native-perf-20261217/bench/wrappers
S=/private/tmp/claude-501/s/022577916842/scratchpad/r7
c=$1; nm=$2
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running: no build" >&2; exit 3; }
cd "$(dirname "$0")/../../../.."
T=$S/tree-$nm; rm -rf "$T"; mkdir -p "$T"
if [ "$c" = dwdr ]; then
    git archive b56dd3a4 research/native59/phase4j src | tar -x -C "$T"
    git show claude/p4j-dw:research/native59/phase4j/inverse.c > "$T/research/native59/phase4j/inverse.c"
    git show claude/p4j-dr:research/native59/phase4j/model/pjm.c > "$T/research/native59/phase4j/model/pjm.c"
else
    git archive "$c" research/native59/phase4j src | tar -x -C "$T"
fi
here=$T/research/native59/phase4j; root=$T
cd "$here"
cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX -I"$WRAP" -I"$here" -I"$root/src" \
    cli.c "$here/frame.c" "$here/sort.c" "$here/inverse.c" "$here/model/pjm.c" "$root/src/algo/krans.c" "$root/src/algo/par.c" \
    -lpthread -o "$BIN/p4j-$nm"
(cd "$BIN" && shasum -a 256 "p4j-$nm" | tee "p4j-$nm.sha256")
rm -rf "$T"
