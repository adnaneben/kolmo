#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Invoke through the Mac guard, one profile per invocation, from repository root.
set -eu
src=${I4_SOURCE:-$PWD/research/native59/phase4i}
f=$PWD/research/native59/phase4i/checks/f
mode=$1
dst=$2
case "$dst" in /*) ;; *) echo 'absolute destination required' >&2; exit 2;; esac
mkdir "$dst"
export TMPDIR="$dst"
case "$mode" in
 opt) extra=-O2;;
 asan) extra="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all";;
 tsan) extra="-O1 -g -fno-omit-frame-pointer -fsanitize=thread";;
 *) exit 2;;
esac
build() {
    cc -std=c11 -Wall -Wextra -Werror $extra "$@"
}
unit() {
    build -Dmalloc=f_malloc -Dcalloc=f_calloc -Dfree=f_free -c "$@"
}
unit -DI4B_DEPTH=1 -Dh4e_enc=e1_enc -Dh4e_dec=e1_dec "$src/b/b.c" -o "$dst/e1.o"
unit -DI4B_DEPTH=8 -Dh4e_enc=e2_enc -Dh4e_dec=e2_dec "$src/b/b.c" -o "$dst/e2.o"
unit "$src/c/c.c" -o "$dst/ic.o"
build "$f/pool.c" "$dst"/*.o -lpthread -o "$dst/cohort"
(cd "$dst"; ./cohort > pool.csv)
python3 -B "$f/verify.py" "$mode" "$dst" "$src"
