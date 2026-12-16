#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Guarded, serialized, untimed. First argument must name a new scratch directory.
set -eu
test "$#" = 1
mkdir "$1"
out=$(cd "$1" && pwd)
export TMPDIR="$out"
f=$PWD/research/native59/phase4i/f
k=$PWD/research/native59/phase4g/k
mem=$PWD/research/native59/phase4g/memory
shasum -a 256 -c "$f/inputs.sha256"
python3 -B "$k/generate.py" "$out"
cat >> "$out/outer.c" <<'END'

/* Private trim only between completed jobs. Detach before freeing. */
void f_trim(void) {
    pthread_once(&kz_ct_once,kz_ct_init);
    if (kz_ct_ok) {
        kz_ct *t=pthread_getspecific(kz_ct_key);
        if (t) {
            if (pthread_setspecific(kz_ct_key,NULL)) abort();
            kz_ct_free(t);
        }
    }
}
END
build() {
    "${CC:-cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-missing-field-initializers \
        -Wno-misleading-indentation -ffp-contract=off -Isrc -Isrc/algo \
        -I"$k" -I"$mem" -I"$out" -I"$f" "$@"
}
build -O2 "$f/stock.c" src/algo/klz.c src/algo/khuf.c src/algo/krans.c \
    src/algo/par.c -lpthread -o "$out/stock"
for src in "$out/outer.c" src/algo/khuf.c src/algo/krans.c src/algo/par.c "$k/exact.c"; do
    build ${FLAGS:--O2} -include "$f/probe.h" -c "$src" -o "$out/$(basename "$src").o"
done
build ${FLAGS:--O2} "$f/run.c" "$out"/*.o -lpthread -o "$out/run"
(
    cd "$out"
    ./run > batches.csv
    ./stock < verify.bin
)
