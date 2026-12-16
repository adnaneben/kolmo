#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# From repository root via research/native59/devguard/devguard.py (was guard.py before 2026-12-16). All generated files are private.
set -eu
k=$PWD/research/native59/phase4g/k
old=$PWD/research/native59/phase4cdef/krans-pack
b=$PWD/research/native59/phase4b
d=$PWD/research/native59/phase4d
out=$(mktemp -d /tmp/kolmo-k.XXXXXXXX)
trap 'rm -rf "$out"' EXIT
export TMPDIR="$out"
test "$(git hash-object src/algo/krans.c)" = ba1349a0d9eab4893fd8e7c53da922145afe1ab3
test "$(git hash-object src/algo/klz.c)" = 7f4c697d5ab5f164355178175e64d770d71cf052
test "$(git hash-object "$d/frame.c")" = 966c1284da9676d947ac768f7e9ea4435752bc50
python3 -B "$k/generate.py" "$out"
build() {
    "${CC:-cc}" -std=gnu11 -Wall -Wextra -Werror -ffp-contract=off ${CFLAGS:--O2} \
        -Isrc -Isrc/algo -Itests/independence -I"$b" -I"$d" -I"$out" -I"$k" "$@"
}
trace() { build -DD4_TRACE -include "$d/probe.h" -c "$@"; }
klz() { build -Wno-missing-field-initializers -Wno-misleading-indentation -c "$@"; }
trace src/algo/krans.c -o "$out/stock.o"
trace "$k/exact.c" -o "$out/exact.o"
trace "$d/frame.c" -Dkolmo_krans_compress=kp_frame_route -o "$out/frame.o"
trace "$b/sort.c" -o "$out/sort.o"
trace "$b/inverse.c" -o "$out/inverse.o"
trace src/algo/par.c -o "$out/par.o"
klz src/algo/klz.c -Dkolmo_krans_compress_lim=kp_klz_route -o "$out/klz.o"
build -c tests/independence/inputs.c -o "$out/inputs.o"
build -c src/algo/khuf.c -o "$out/khuf.o"
build -c "$d/probe.c" -o "$out/probe.o"
build "$old/test.c" "$out"/*.o -lpthread -o "$out/check"
build "$old/concurrent.c" "$out/probe.o" "$out/inputs.o" "$out/stock.o" \
    "$out/exact.o" -lpthread -o "$out/concurrent"
(
    cd "$out"
    mkdir -p build/krans-pack
    ./check > results.csv 2>summary.txt || { cat summary.txt >&2; exit 1; }
    grep -Fx 'direct=8173 accepted=2412 refused=5761 stock_alloc_faults=1149' summary.txt
    ./concurrent > concurrent.csv
    cmp "$old/concurrent.csv" concurrent.csv
    cat concurrent.csv
    python3 -B - "$old/evidence.csv" <<'PY'
import csv, hashlib, sys
with open('build/krans-pack/vectors.raw','rb') as buf, open('results.csv') as f, open(sys.argv[1]) as e:
    rows, target = csv.reader(f), csv.reader(e)
    assert next(rows) == next(target)[:-2]
    def digest(n):
        data = buf.read(n)
        assert len(data) == n
        return hashlib.sha256(data).hexdigest()
    for i,row in enumerate(rows,1):
        z = int(row[3])
        assert row + [digest(int(row[1].split(':')[1])), digest(z) if z else '-'] == next(target)
    assert i == 33 and not buf.read(1) and not list(target)
    print('legacy_frame_matches',i)
PY
)
trace "$out/old.c" -Dkolmo_krans_bound=old_bound -Dkolmo_krans_compress=old_pack \
    -Dkolmo_krans_compress_lim=old_limit -Dkolmo_krans_decompress=old_decode -o "$out/old.o"
trace "$out/direct.c" -o "$out/direct.o"
klz -DD4_TRACE -include "$d/probe.h" -Drealloc=kg_unexpected_realloc \
    "$out/outer.c" -o "$out/outer.o"
trace src/algo/khuf.c -o "$out/traced_huf.o"
build "$k/panel.c" "$out/probe_more.c" "$out/direct.o" "$out/outer.o" "$out/inputs.o" \
    "$out/stock.o" "$out/exact.o" "$out/old.o" "$out/traced_huf.o" "$out/sort.o" \
    "$out/inverse.o" "$out/par.o" -lpthread -o "$out/panel"
(cd "$out"; ./panel > panel.csv)
python3 -B "$k/hashes.py" "$out"
test "$(git hash-object src/experimental/krc.c)" = ca03a019a19728efa28c560351fb21b39ee17e02
test "$(git hash-object src/experimental/krc_parallel.inc)" = ea9e7cd50e77f13136bc65f53d5c9b328699afc0
build -Wno-missing-field-initializers -Wno-misleading-indentation "$k/narrow.c" \
    -lpthread -o "$out/narrow"
(cd "$out"; ./narrow > numeric.csv)
python3 -B "$k/hashes.py" "$out" numeric
