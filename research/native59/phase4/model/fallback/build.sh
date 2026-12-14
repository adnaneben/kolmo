#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=$1
src=$PWD
build() {
    tail -1 "${REVIEW:?set REVIEW}/evidence/quiet-window.log" | grep -q ' end ' ||
        { echo 'Exclusive queue active or unknown' >&2; exit 2; }
    cc -std=c11 -Wall -Wextra -Werror -O3 -I. -I.. -I../../../src/algo "$@"
}
# Supply the unchanged M4 decoder and the generated M4 pipeline translation unit.
unset ARCH
../ablate.sh "$d"
cd ../../../phase3
build -Dp3_copies=p4_retry_copies -Dkrans_encode=p4_ans_encode \
    -Dkrans_decode=p4_ans_decode -c "$d/pipeline.c" -o "$d/retry-pipeline.o"
f=../../../src/algo
build -DP4_RETRY_SCREEN -pthread "$f/par.c" chains/chains.c filters.c \
    "$d/retry-pipeline.o" model/model.c sort/sort.c ../rank.c ../compact.c \
    "$f/klzp/klzp.c" "$f/krange/krange.c" "$src/retry.c" "$src/../copies.c" \
    "$src/../lagans.c" "$src/../screen.c" -o "$d/retry"
