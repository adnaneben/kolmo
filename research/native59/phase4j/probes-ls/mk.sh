#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): copy of lane TF's probes-tf/mk.sh (claude/p4j-tf), unchanged but for this line. Its header:
# CLAUDE 2026-12-26 (lane TF): new file, not Codex code. Builds the bench command line exactly as build.sh cli's native
# p4j-<name> (same flags, same argument order: -O3 -mcpu=native -ffp-contract=off, default policy B4_PJM_MIX) from the
# phase4j folder SRC into OUT, with extra compiler flags EXTRA (e.g. -DP4J_PROF for the stage profiler, -DTF_CHECK).
#   sh mk.sh SRC OUT [EXTRA...]
set -eu
here=$(cd "$1" && pwd -P); out=$2; shift 2
root=$(cd "$here/../../.." && pwd -P)
WRAP=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
cd "$here"
cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX "$@" -I"$WRAP" -I"$here" -I"$root/src" \
  cli.c "$here/frame.c" "$here/sort.c" "$here/inverse.c" "$here/model/pjm.c" "$root/src/algo/krans.c" "$root/src/algo/par.c" \
  -lpthread -o "$out"
