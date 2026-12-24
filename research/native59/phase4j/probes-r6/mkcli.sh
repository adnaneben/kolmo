#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code; integration helper (copy of probes-r5/mkcli.sh with this
# worktree's path). mkcli.sh OUT [extra flags]: build.sh cli's native p4j-<v> line (default policy B4_PJM_MIX).
# Refuses to build while an official timing runs (quiet-window.log's last line has no " end ").
set -eu
W=/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_9f513b26-bba-7
here=$W/research/native59/phase4j; root=$W
WRAP=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
QW=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
out=$1; shift
tail -n 1 "$QW" | grep -q " end " || { echo "official timing running: no build" >&2; exit 3; }
cd $here
cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX "$@" -I"$WRAP" -I"$here" -I"$root/src" cli.c frame.c sort.c inverse.c model/pjm.c $root/src/algo/krans.c $root/src/algo/par.c -lpthread -o "$out"
shasum -a 256 "$out"
