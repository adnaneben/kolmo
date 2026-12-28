#!/bin/sh
# CLAUDE 2026-12-25 (lane DR): build one command-line variant with build.sh cli's flags (+ extra -D flags) into
# the lane's scratch.   mkvar.sh NAME [EXTRA FLAGS...]
set -eu
H=/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_4d2a5633-09b-3/research/native59/phase4j
root=/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_4d2a5633-09b-3
WRAP=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
out=/private/tmp/claude-501/s/022577916842/scratchpad/dr/bin
mkdir -p "$out"
name=$1; shift
cd "$H"
nice -n 10 cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX "$@" -I"$WRAP" -I"$H" -I"$root/src" \
  cli.c "$H/frame.c" "$H/sort.c" "$H/inverse.c" "$H/model/pjm.c" "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$out/$name"
shasum -a 256 "$out/$name"
