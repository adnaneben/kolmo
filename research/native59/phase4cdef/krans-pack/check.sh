#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Run from repository root through research/native59/devguard/devguard.py (was guard.py before 2026-12-16). All objects stay in build/.
set -eu
k=research/native59/phase4cdef/krans-pack
b=research/native59/phase4b
d=research/native59/phase4d
out=build/krans-pack
mkdir -p "$out"
export TMPDIR="$PWD/$out"
test "$(git hash-object src/algo/krans.c)" = ba1349a0d9eab4893fd8e7c53da922145afe1ab3
test "$(git hash-object src/algo/klz.c)" = 7f4c697d5ab5f164355178175e64d770d71cf052
test "$(git hash-object "$d/frame.c")" = 966c1284da9676d947ac768f7e9ea4435752bc50
{
    sed '/\/\* encode backwards, state k/,$d' src/algo/krans.c
    cat "$k/tail.inc"
    sed -n '/^int kolmo_krans_decompress(/,$p' src/algo/krans.c
} > "$out/packed.c"
build() {
    "${CC:-cc}" -std=gnu11 -Wall -Wextra -Werror -ffp-contract=off ${CFLAGS:--O2} \
        -Isrc -Isrc/algo -Itests/independence -I"$b" -I"$d" "$@"
}
trace() { build -DD4_TRACE -include "$d/probe.h" -c "$@"; }
trace src/algo/krans.c -o "$out/stock.o"
trace "$out/packed.c" -Dkolmo_krans_bound=kp_bound -Dkolmo_krans_compress=kp_pack \
    -Dkolmo_krans_compress_lim=kp_limit -Dkolmo_krans_decompress=kp_decode -o "$out/packed.o"
trace "$d/frame.c" -Dkolmo_krans_compress=kp_frame_route -o "$out/frame.o"
trace "$b/sort.c" -o "$out/sort.o"
trace "$b/inverse.c" -o "$out/inverse.o"
trace src/algo/par.c -o "$out/par.o"
build -Wno-missing-field-initializers -Wno-misleading-indentation -c src/algo/klz.c \
    -Dkolmo_krans_compress_lim=kp_klz_route -o "$out/klz.o"
build "$k/test.c" "$d/probe.c" tests/independence/inputs.c src/algo/khuf.c \
    "$out/stock.o" "$out/packed.o" "$out/frame.o" "$out/sort.o" "$out/inverse.o" \
    "$out/par.o" "$out/klz.o" -lpthread -o "$out/check"
"$out/check" > "$out/results.csv"
build "$k/concurrent.c" "$d/probe.c" tests/independence/inputs.c \
    "$out/stock.o" "$out/packed.o" -lpthread -o "$out/concurrent"
"$out/concurrent" > "$out/concurrent.csv"
cmp "$k/concurrent.csv" "$out/concurrent.csv"
python3 -B - "$out" <<'PY'
from pathlib import Path
import csv, hashlib, sys
root = Path(sys.argv[1])
with (root/'vectors.raw').open('rb') as buf, (root/'results.csv').open() as f:
    rows = csv.reader(f)
    writer = csv.writer(sys.stdout, lineterminator='\n')
    writer.writerow(next(rows) + ['input_sha256', 'frame_sha256'])
    def digest(n):
        data = buf.read(n)
        if len(data) != n:
            raise ValueError('short sample')
        return hashlib.sha256(data).hexdigest()
    for row in rows:
        z = int(row[3])
        writer.writerow(row + [digest(int(row[1].split(':')[1])), digest(z) if z else '-'])
    if buf.read(1):
        raise ValueError('trailing data')
PY
