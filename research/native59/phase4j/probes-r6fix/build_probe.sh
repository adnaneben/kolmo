#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file. Builds a probe of probes-r6fix/ that includes frame.c whole (as
# probes-g2/build_guard2.sh does), with the bench flags.
#   sh probes-r6fix/build_probe.sh SRC.c OUT [EXTRA CFLAGS...]
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
src=$1; out=$2; shift 2
cd "$here"
cc -O3 -mcpu=native -ffp-contract=off -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -DP4J_G2_PROBE "$@" -I. -I"$root/src" \
   "$src" sort.c inverse.c model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$out"
