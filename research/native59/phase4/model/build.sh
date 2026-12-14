#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=$1
build() {
    tail -1 "${REVIEW:?set REVIEW to the review directory}/evidence/quiet-window.log" | grep -q ' end ' ||
        { echo 'Exclusive queue active or unknown' >&2; exit 2; }
    if [ "$#" -gt 0 ] && [ -n "${ARCH:-}" ]; then
        cc -arch "$ARCH" "$@"
    else
        cc "$@"
    fi
}
cd ../../phase3
./build.sh "$d/p3" ../phase4/model/screen.c
f=../../../src/algo
build -std=c11 -Wall -Wextra -Werror -O3 -I. -I.. -I"$f" -Dp3_copies=p4_copies -c pipeline.c -o "$d/pipeline.o"
build -std=c11 -Wall -Wextra -Werror -O3 -I. -I.. -I"$f" -pthread \
    "$f/par.c" chains/chains.c filters.c "$d/pipeline.o" model/model.c sort/sort.c \
    ../rank.c ../compact.c "$f"/klzp/klzp.c "$f"/krange/krange.c \
    ../phase4/model/copies.c ../phase4/model/screen.c -o "$d/p4"
