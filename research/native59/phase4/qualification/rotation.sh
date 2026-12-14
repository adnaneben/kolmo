#!/bin/sh
# Build separate unmodified reference and KSA-only test binaries.
set -eu
cd "$(dirname "$0")"
q=$PWD
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd ../../../..
git archive 8e2d15029a09eebb9060f473a774c944774304c8 src/algo > "$tmp/src.tar"
tar xf "$tmp/src.tar" -C "$tmp"
run() { python3 "$q/idle.py" "$@"; }
compile() {
    run "${CC:-cc}" -O2 -std=c11 -pthread -I"$tmp/src" -Isrc/algo -I"$q" "$q/rotation-test.c" "$@"
}
compile "$tmp/src/algo/sais/sais.c" "$tmp/src/algo/par.c" -o "$tmp/ref"
run "$tmp/ref" > "$tmp/expected"
python3 - "$tmp/src/algo/kbz2.c" <<'PY'
from pathlib import Path
import sys
f=Path(sys.argv[1])
s=f.read_text()
a=s.index('typedef struct {\n    uint8_t *tt;')
b=s.index('\n}',s.index('static int32_t bz_sort(',a))+2
s=s[:a]+'#include "rotation.h"'+s[b:]
s=s.replace('#include "algo/sais/sais.h"','')
assert 'kolmo_sais_' not in s
f.write_text(s)
PY
compile src/algo/ksa/ksa.c -o "$tmp/native"
run "$tmp/native" > "$tmp/obtained"
cmp "$tmp/expected" "$tmp/obtained"
echo "identical origin, rotations and complete bzip2 output on this sample"
shasum -a 256 < "$tmp/obtained"
compile src/algo/ksa/ksa.c -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -o "$tmp/checked"
run "$tmp/checked" > "$tmp/sanitized"
cmp "$tmp/expected" "$tmp/sanitized"
echo "ASan + UBSan candidate matches reference"
