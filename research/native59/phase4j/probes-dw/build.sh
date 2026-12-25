#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DW): builds lane DW's step-0 probes into build/p4j-dw/ (git-ignored), with the bench
# binaries' optimisation flags (-O3 -mcpu=native -ffp-contract=off).
#   sh research/native59/phase4j/probes-dw/build.sh NAME [CFLAGS...]
#     dwbench-NAME: dwbench.c (base mask_walk() against dw_walk.h's variant) with the given -D knobs, e.g.
#     sh build.sh L64 -DDW_LANES=64        sh build.sh aa -DDW_AA
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j-dw
mkdir -p "$d"
CC=${CC:-cc}
name=$1; shift
OPT="-O3 -mcpu=native -ffp-contract=off"
# heapcmp: this tree's b4_inverse_heap() against the base's (p4j-r6fix b56dd3a4), every n (heapcmp.c)
if [ "$name" = heapcmp ]; then
    git -C "$root" show b56dd3a4:research/native59/phase4j/inverse.c > "$d/old_inverse.c"
    R="-Db4_inverse=old_b4_inverse -Db4_inverse_heap=old_b4_inverse_heap -Db4_inverse_scratch=old_b4_inverse_scratch"
    R="$R -Db4_inverse_links=old_b4_inverse_links -Db4_inverse_chk_bytes=old_b4_inverse_chk_bytes"
    # shellcheck disable=SC2086
    $CC -std=c11 -O2 $R -I"$here" -I"$root/src" -c "$d/old_inverse.c" -o "$d/old_inverse.o"
    $CC -std=c11 -O2 -Wno-unused-function "$@" -I"$here" -I"$root/src" "$here/probes-dw/heapcmp.c" "$here/model/pjm.c" \
        "$d/old_inverse.o" "$root/src/algo/par.c" -lpthread -o "$d/heapcmp"
    exit 0
fi
# walkdiff-VARIANT: walkdiff.c (this tree's inverse.c against the base's, b56dd3a4) with the given flags; e.g.
#   sh build.sh walkdiff-o2 -O2      sh build.sh walkdiff-san -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
case $name in walkdiff-*)
    git -C "$root" show b56dd3a4:research/native59/phase4j/inverse.c > "$d/old_inverse.c"
    R="-Db4_inverse=old_b4_inverse -Db4_inverse_heap=old_b4_inverse_heap -Db4_inverse_scratch=old_b4_inverse_scratch"
    R="$R -Db4_inverse_links=old_b4_inverse_links -Db4_inverse_chk_bytes=old_b4_inverse_chk_bytes"
    # shellcheck disable=SC2086
    $CC -std=c11 "$@" $R -I"$here" -I"$root/src" -c "$d/old_inverse.c" -o "$d/old_inverse-$name.o"
    $CC -std=c11 -Wall -Wextra -Wno-unused-function "$@" -I"$here" -I"$root/src" "$here/probes-dw/walkdiff.c" \
        "$here/inverse.c" "$here/sort.c" "$here/model/pjm.c" "$d/old_inverse-$name.o" "$root/src/algo/krans.c" \
        "$root/src/algo/par.c" -lpthread -o "$d/$name"
    exit 0 ;;
esac
echo "+ $CC -std=c11 $OPT $* dwbench.c -> $d/dwbench-$name" >&2
$CC -std=c11 -Wall -Wextra -Wno-unused-function $OPT "$@" -I"$here" -I"$root/src" "$here/probes-dw/dwbench.c" \
    "$here/sort.c" "$root/src/algo/par.c" -lpthread -o "$d/dwbench-$name"
