#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): probe builds of lane D1 (never bench binaries).
#   sh build.sh prof OUT   the command-line codec with the decoder's stage timers (prof_d1.h): inverse.c through
#                          mkprof.py, pjm_dec_t() timed through pjm_prof.c; flags of the bench binaries
#   sh build.sh linkcli OUT [CFLAGS]  the command-line codec whose frame decoder checks every block it decodes through
#                          the links against pjm_dec_t() + the column build (linkdiff.c); CFLAGS e.g. -DP4J_TEST_SCALE
#   sh build.sh linkdiff OUT [CFLAGS] linkdiff.c's own program: boundary columns
#   sh build.sh walkab OUT       walkab.c: step 3's walk A/B (the starts added by a pass, or by the walk)
#   sh build.sh pjtest DIR       model/pjtest.c with pjlinks.c (every decode also through pjm_dec_links()): DIR/pjtest,
#                          pjtest-san, pjtest-seg, pjtest-seg-san (model/build.sh's flags)
set -eu
cd "$(dirname "$0")"
here=$(pwd -P)
p=$(cd .. && pwd -P)
root=$(cd ../../../.. && pwd -P)
WRAP=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
OPT="-O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra"
INC="-I$here -I$p -I$WRAP -I$root/src"
LIBS="$root/src/algo/krans.c $root/src/algo/par.c -lpthread"
case "${1:-}" in
prof)
    out=$2
    tmp=$(mktemp -d)
    python3 "$here/mkprof.py" "$p/inverse.c" "$tmp/inverse_prof.c"
    cc $OPT $INC -DP4J_CLI_POLICY=B4_PJM_MIX -c "$p/frame.c" -Dpjm_dec_t=pjm_dec_t_prof -Dpjm_dec_links=pjm_dec_links_prof -o "$tmp/frame.o"
    cc $OPT $INC -DP4J_CLI_POLICY=B4_PJM_MIX "$p/cli.c" "$tmp/frame.o" "$p/sort.c" "$tmp/inverse_prof.c" \
        "$p/model/pjm.c" "$here/pjm_prof.c" $LIBS -o "$out"
    rm -rf "$tmp"
    ;;
linkcli)
    out=$2; extra=${3:-}
    tmp=$(mktemp -d)
    cc $OPT $extra $INC -DP4J_CLI_POLICY=B4_PJM_MIX -Dpjm_dec_links=probe_dec_links -c "$p/frame.c" -o "$tmp/frame.o"
    cc $OPT $extra $INC -DP4J_CLI_POLICY=B4_PJM_MIX "$p/cli.c" "$tmp/frame.o" "$p/sort.c" "$here/linkdiff.c" \
        "$p/model/pjm.c" $LIBS -o "$out"
    rm -rf "$tmp"
    ;;
walkab)
    out=$2
    cc $OPT $INC "$here/walkab.c" "$p/sort.c" $LIBS -o "$out"
    ;;
linkdiff)
    out=$2; extra=${3:-}
    cc $OPT $extra $INC -DLINKDIFF_MAIN "$here/linkdiff.c" "$p/model/pjm.c" $LIBS -o "$out"
    ;;
pjtest)
    out=$2; mkdir -p "$out"
    W="-std=c11 -O3 -Wall -Wextra -Werror"
    SAN="-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"
    REN="-Dpjm_dec=probe_dec -Dpjm_dec_t=probe_dec_t"
    for v in pjtest pjtest-san pjtest-seg pjtest-seg-san; do
        F=$W; case $v in *san*) F=$SAN ;; esac
        SEG=""; case $v in *seg*) SEG="-DPJM_SEG_BYTES=4096" ;; esac
        tmp=$(mktemp -d)
        cc $F $SEG -I"$p/model" -I"$root/src" $REN -c "$p/model/pjtest.c" -o "$tmp/t.o"
        cc $F $SEG -I"$p/model" -I"$root/src" "$tmp/t.o" "$here/pjlinks.c" "$p/model/pjm.c" "$root/src/algo/par.c" \
            -lpthread -o "$out/$v"
        rm -rf "$tmp"
    done
    ;;
*) echo "usage: build.sh prof|linkcli|linkdiff|pjtest OUT [CFLAGS]" >&2; exit 2 ;;
esac
