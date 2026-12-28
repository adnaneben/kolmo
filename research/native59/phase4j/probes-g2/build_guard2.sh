#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file. Builds probes-g2/guard2.c (frame.c's guard on files) with the bench flags.
#   sh probes-g2/build_guard2.sh OUT [EXTRA CFLAGS...]
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
out=$1; shift
cd "$here"
cc -O3 -mcpu=native -ffp-contract=off -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -DP4J_G2_PROBE "$@" -I. -I"$root/src" \
   probes-g2/guard2.c sort.c inverse.c model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$out"
