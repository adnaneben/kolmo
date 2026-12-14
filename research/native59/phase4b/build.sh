#!/bin/sh
set -eu
cd "$(dirname "$0")"
root=../../..
d="$root/build/p4b"
mkdir -p "$d"
case ${1:-test} in
    panel|five) target=$1; shift
        # Keep derived references out of standalone candidate builds.
        cc -O3 -std=gnu11 -I"$root/src" -I"$root/tests/independence" \
          "$target.c" frame.c sort.c inverse.c "$root"/tests/independence/impl_ref.c \
          "$root"/tests/independence/inputs.c "$root"/src/codecs/bwt_stream.c \
          "$root"/src/algo/sais/sais.c "$root"/src/algo/lzp.c "$root"/src/algo/qlfc.c \
          "$root"/src/algo/krans.c "$root"/src/algo/par.c -lpthread "$@" -o "$d/$target" ;;
    *) dest=$1; shift
       cc -std=c11 -O3 -Wall -Wextra -Werror -I"$root/src" -I"$root/tests/independence" \
          frame.c sort.c inverse.c "$root"/src/algo/krans.c "$root"/src/algo/par.c \
          "$root"/tests/independence/inputs.c -lpthread "$@" -o "$d/$dest" ;;
esac
