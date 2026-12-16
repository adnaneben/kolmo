#!/bin/sh
# Run from any directory. Temporary objects, outputs and sources live here.
set -eu
# Since 2026-12-16 this runs under the shared slot-and-log guard (devguard, finding B155-1);
# evidence committed before then was produced under phase4cdef/guard.py, which took no slot.
cd "$(dirname "$0")"
if [ "${1:-}" != --guarded ]; then
    exec python3 -B ../../devguard/devguard.py nice -n 19 sh ./check.sh --guarded "$@"
fi
shift
p=$PWD/../..
b=$p/phase4b
d=$p/phase4d
src=$p/../../src
cc=${CC:-cc}
tmp=$(mktemp -d .tmp.XXXXXXXX)
tmp=$PWD/$tmp
trap 'rm -rf "$tmp"' EXIT
case $(uname -s) in
    Darwin) strip=-Wl,-dead_strip ;;
    Linux) strip=-Wl,--gc-sections ;;
    *) exit 2 ;;
esac
# Use only Kolmo's definitions, no reimplementation of the header steps.
sed -n '/^#define TSLACK /p; /^#define TBL_SLACK(/p' "$src/transforms/common.h" > "$tmp/constants.h"
sed -n '/^static const uint32_t kmem_steps/,/^}/p' "$src/core/memory.c" >> "$tmp/constants.h"
"$cc" -std=gnu11 -O2 -ffp-contract=off -fdata-sections -ffunction-sections "$strip" \
    -I"$src" production.c -lm -lpthread -o "$tmp/production"
"$tmp/production" "$tmp/table" > "$tmp/production.csv"
flags="-std=c11 -O2 -ffp-contract=off -Wall -Wextra -Werror"
case $(uname -m) in x86_64) flags="$flags -march=x86-64";; esac
here=$PWD
(
    cd "$tmp"
    trace() {
        "$cc" $flags ${CHECK_FLAGS:-} -I"$b" -I"$src" -I"$d" -DD4_TRACE -include "$d/probe.h" -c "$@"
    }
    trace "$p/phase4cdef/exchange.c" "$b/sort.c" "$b/inverse.c" "$src/algo/krans.c" \
        "$src/algo/par.c" "$p/phase4e/kernels.c"
    trace "$p/phase4c/model/model.c" -include "$here/model_probe.h"
    trace "$p/phase4c/transform/inverse.c" -o paired.o
    trace "$d/frame.c" -DP4E -include "$p/phase4e/kernels.h" -Db4_inverse=c4_inverse
    "$cc" $flags ${CHECK_FLAGS:-} -I. -I"$d" "$here/check.c" "$d/probe.c" ./*.o -lpthread -o check
    ./check table > admission.csv
    "$cc" $flags ${CHECK_FLAGS:-} -I. -I"$d" "$here/batch.c" "$d/probe.c" ./*.o -lpthread -o batch
    ./batch table > batch.csv
)
case "${1:-}" in
    save) mkdir -p evidence; cp "$tmp/"*.csv evidence/ ;;
    "") for f in production admission batch; do cmp "$tmp/$f.csv" "evidence/$f.csv"; done ;;
    *) exit 2 ;;
esac
