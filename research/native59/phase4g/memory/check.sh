#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
# Since 2026-12-16 this runs under the shared slot-and-log guard (devguard, finding B155-1);
# evidence committed before then was produced under phase4cdef/guard.py, which took no slot.
cd "$(dirname "$0")"
if [ "${1:-}" != --guarded ]; then
    exec python3 -B ../../devguard/devguard.py nice -n 19 sh ./check.sh --guarded "$@"
fi
shift
# `asan` and `tsan` (added 2026-12-16, finding D159-2) build check.c with the
# sanitizer and run every admission schedule, including the 4- and 10-job
# races that G4_BOUNDED leaves out, then compare both CSVs with the committed
# ones. The committed CSVs and the README's bounded sanitizer runs predate
# these modes. check.c has no switch for allocation faults during a race, so
# that case still needs a change to check.c.
case "${1:-}" in
    asan)
        CHECK_FLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
        unset G4_BOUNDED
        set -- ;;
    tsan)
        CHECK_FLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=thread"
        unset G4_BOUNDED
        set -- ;;
esac
here=$PWD
p=$(cd ../.. && pwd)
src=$p/../../src
b=$p/phase4b
d=$p/phase4d
i=$p/phase4cdef
cc=${CC:-cc}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/g4-memory.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
case $(uname -s) in
    Darwin) strip=-Wl,-dead_strip ;;
    Linux) strip=-Wl,--gc-sections ;;
    *) exit 2 ;;
esac
sed -n '/^#define TSLACK /p; /^#define TBL_SLACK(/p' "$src/transforms/common.h" > constants.h
sed -n '/^static const uint32_t kmem_steps/,/^}/p' "$src/core/memory.c" >> constants.h
sed -e 's|"core/memory.c"|"slab.h"|' -e '/^#include "transforms\/table.c"/q' "$src/kolmo.c" > table-prefix.h
flags="-O2 -ffp-contract=off -ffunction-sections -fdata-sections"
case $(uname -m) in x86_64) flags="$flags -march=x86-64";; esac
build() {
    "$cc" $flags ${CHECK_FLAGS:-} -I. -I"$src" -I"$here" -I"$b" "$@"
}
build -std=gnu11 -c "$here/table.c"
flags="$flags -std=c11 -Wall -Wextra -Werror"
trace() {
    build -DG4_TRACE -include "$here/hook.h" -c "$@"
}
trace "$i/exchange.c" "$b/sort.c" "$b/inverse.c" "$src/algo/krans.c" \
    "$src/algo/par.c" "$p/phase4e/kernels.c" "$p/phase4c/model/model.c"
trace "$p/phase4c/transform/inverse.c" -o paired.o
trace "$d/frame.c" -DP4E -include "$p/phase4e/kernels.h" -Db4_inverse=c4_inverse
build "$here/check.c" ./*.o "$strip" -lpthread -lm -o check
./check > schedules.csv
# Separate stock T1 executable. No hooks, paired inverse or delta dispatch.
sed '/^#include "transforms\/table.c"/q' "$src/kolmo.c" > stock-prefix.h
"$cc" -std=gnu11 -O2 -ffp-contract=off -ffunction-sections -fdata-sections \
    -I. -I"$src" -I"$b" "$here/stock.c" "$i/exchange.c" "$b/sort.c" \
    "$b/inverse.c" "$src/algo/krans.c" "$src/algo/par.c" "$b/frame.c" \
    "$p/phase4c/model/model.c" "$strip" -lpthread -lm -o stock
python3 -B "$here/verify.py" > frames.csv
if [ -n "${G4_BOUNDED:-}" ]; then
    test -z "${1:-}"
    awk -F, '$2!="race" || $3+$4<=2' "$here/schedules.csv" | cmp - schedules.csv
    cmp frames.csv "$here/frames.csv"
    exit
fi
case "${1:-}" in
    save) cp schedules.csv frames.csv "$here/" ;;
    "") for f in schedules frames; do cmp "$f.csv" "$here/$f.csv"; done ;;
    *) exit 2 ;;
esac
