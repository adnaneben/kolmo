#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane M1): new file, not Codex code. A development build of the bench command line from this
# tree with the flags of bench/bin/p4j-rf (build.sh cli's native line): sh probes-m1/bld.sh OUT [EXTRA CFLAGS...]
set -eu
here=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "$here/../../.." && pwd -P)
WRAP=${WRAP:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers}
out=$1; shift
cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX "$@" -I"$WRAP" -I"$here" \
   -I"$root/src" "$here/cli.c" "$here/frame.c" "$here/sort.c" "$here/inverse.c" "$here/model/pjm.c" \
   "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$out"
