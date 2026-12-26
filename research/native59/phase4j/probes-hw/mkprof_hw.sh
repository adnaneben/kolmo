#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only. Builds lane D1's stage profiler (probes-d1/build.sh prof: model / build
# passes / walk timers) from the phase4j folder SRC. inverse.c's walk is called as INV_WALK() since lane D1's link
# differential, which probes-d1/mkprof.py's patterns predate: the calls are spelled run_walk() again in a temporary copy
# (INV_WALK is run_walk in every build but linkdiff's, so the code is the same), then mkprof.py patches that copy.
#   sh mkprof_hw.sh SRC OUT
set -eu
here=$(cd "$(dirname "$0")" && pwd -P)
p=$(cd "$1" && pwd -P); out=$2
root=$(cd "$here/../../../.." && pwd -P)
d1=$here/../probes-d1
WRAP=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
OPT="-O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra"
INC="-I$d1 -I$p -I$WRAP -I$root/src"
LIBS="$root/src/algo/krans.c $root/src/algo/par.c -lpthread"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/hwprof.XXXXXX")
sed 's/return INV_WALK(&j,threads);/return run_walk(\&j,threads);/' "$p/inverse.c" > "$tmp/inverse_src.c"
python3 "$d1/mkprof.py" "$tmp/inverse_src.c" "$tmp/inverse_prof.c"
cp "$p"/*.h "$tmp/" 2>/dev/null || true
nice -n 10 cc $OPT $INC -DP4J_CLI_POLICY=B4_PJM_MIX -c "$p/frame.c" -Dpjm_dec_t=pjm_dec_t_prof -Dpjm_dec_links=pjm_dec_links_prof -o "$tmp/frame.o"
nice -n 10 cc $OPT $INC -DP4J_CLI_POLICY=B4_PJM_MIX "$p/cli.c" "$tmp/frame.o" "$p/sort.c" "$tmp/inverse_prof.c" \
    "$p/model/pjm.c" "$d1/pjm_prof.c" $LIBS -o "$out"
rm -rf "$tmp"
