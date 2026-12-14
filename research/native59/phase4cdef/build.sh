#!/bin/sh
set -eu
cd "$(dirname "$0")"/../../..
d=${P4X_BUILD:-build/p4x}
p=research/native59
i=$p/phase4cdef
b=$p/phase4b
mkdir -p "$d"
flags="-std=c11 -O3 -Wall -Wextra -Werror -ffp-contract=off -I$b -Isrc -Itests/independence"
case $(uname -m) in x86_64) flags="$flags -march=x86-64";; esac
cc=${CC:-cc}
objs=
for f in "$i"/exchange.c "$i"/worker.c "$b"/sort.c "$b"/inverse.c "$p"/phase4c/transform/inverse.c "$p"/phase4c/model/model.c "$p"/phase4e/kernels.c "$p"/phase4f/route.c "$p"/phase4f/safe.c src/algo/krans.c src/algo/par.c tests/independence/inputs.c; do
    o="$d/$(echo "$f" | tr / _).o"
    $cc $flags "$@" -c "$f" -o "$o"
    objs="$objs $o"
done
for v in ref scalar simd full; do
    opts=
    src=$p/phase4d/frame.c
    case "$v" in
        ref) src=$b/frame.c ;;
        simd|full) opts="-DP4E -include $p/phase4e/kernels.h" ;;
    esac
    if [ "$v" = full ]; then opts="$opts -Db4_inverse=c4_inverse"; fi
    $cc $flags "$@" $opts -c "$src" -o "$d/$v.o"
    $cc "$@" $objs "$d/$v.o" -lpthread -o "$d/$v"
done
