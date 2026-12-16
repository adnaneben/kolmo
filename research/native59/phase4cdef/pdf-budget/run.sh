#!/bin/sh
# Run through research/native59/devguard/devguard.py from repository root (was ../guard.py before 2026-12-16). BASE is an already-built main checkout.
set -eu
P=research/native59/phase4cdef/pdf-budget
D=build/pdf-budget
BASE=${BASE:-../p4-control-review/build/controls/main}
mkdir -p "$D"
export TMPDIR="$PWD/$D"
CFLAGS="-O3 -ffp-contract=off -std=c11 -Wall -Wextra -Werror"
cc $CFLAGS -I"$BASE/src" "$P/replay.c" "$BASE/build/libkolmo.a" -lpthread -lm -o "$D/stock"
cc -O3 -ffp-contract=off -I"$BASE/src" -Dkolmo_pdfd_forward=stock_forward \
   -c "$BASE/src/algo/pdfflate.c" -o "$D/forward.o"
cc $CFLAGS -DPROBE -I"$BASE/src" "$P/replay.c" "$D/forward.o" "$BASE/build/libkolmo.a" \
   -lpthread -lm -o "$D/probe"
python3 -B "$P/cases.py" "$D"
