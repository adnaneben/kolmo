#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code; an integration helper kept as a record (scratch paths as used).
# mkcli.sh OUT [extra flags]: build.sh cli's native p4j-<v> line (default policy B4_PJM_MIX), from this worktree.
set -eu
W=/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_33b1ef45-323-5
here=$W/research/native59/phase4j; root=$W
WRAP=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
out=$1; shift
cd $here
cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX "$@" -I"$WRAP" -I"$here" -I"$root/src" cli.c frame.c sort.c inverse.c model/pjm.c $root/src/algo/krans.c $root/src/algo/par.c -lpthread -o "$out"
shasum -a 256 "$out"
