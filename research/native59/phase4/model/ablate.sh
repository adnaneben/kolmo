#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=$1
d0=$PWD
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
f=../../../src/algo
build -std=c11 -Wall -Wextra -Werror -O3 -I"$f" "$d0/ablate.c" "$d0/lagans.c" "$f/krange/krange.c" -o "$d/ablate"
# New coder gives a distinct experimental magic, never a P3-compatible payload.
sed 's/"N3"/"M4"/g' pipeline.c > "$d/pipeline.c"
build -std=c11 -Wall -Wextra -Werror -O3 -I. -I.. -I"$f" -Dp3_copies=p4_copies \
    -Dkrans_encode=p4_ans_encode -Dkrans_decode=p4_ans_decode -c "$d/pipeline.c" -o "$d/pipeline.o"
build -std=c11 -Wall -Wextra -Werror -O3 -I. -I.. -I"$f" -pthread \
    "$f/par.c" chains/chains.c filters.c "$d/pipeline.o" model/model.c sort/sort.c \
    ../rank.c ../compact.c "$f"/klzp/klzp.c "$f"/krange/krange.c \
    "$d0/copies.c" "$d0/lagans.c" "$d0/screen.c" -o "$d/m4"
