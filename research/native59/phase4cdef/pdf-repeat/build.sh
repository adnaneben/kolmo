#!/bin/sh
set -eu
c=research/native59/phase4cdef/pdf-repeat
w=build/pdf-repeat
lib=$1
dest=$2
shift 2
mkdir -p "$w"
export TMPDIR="$PWD/$w"
python3 -B "$c/instrument.py"
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -ffp-contract=off -D_DARWIN_C_SOURCE \
    -Isrc/algo -I"$c" "$@" "$w/overlay.c" "$lib" -lpthread -lm -o "$dest"
