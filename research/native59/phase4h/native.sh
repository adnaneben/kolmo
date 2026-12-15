#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
p=research/native59/phase4h
case "$1" in /*) ;; *) exit 2 ;; esac
for v in opt portable; do
    d="$1/$v"
    mkdir "$d"
    flags="-O2 -fno-vectorize -fno-slp-vectorize -ffp-contract=off"
    if [ "$v" = opt ]; then
        case "$(uname -s)" in Darwin) cpu=-mcpu=native ;; *) cpu="-march=native -fno-plt" ;; esac
        flags="-O3 $cpu -ffp-contract=off"
    elif ! cc --version | grep -qi clang; then
        flags="-O2 -fno-tree-vectorize -ffp-contract=off"
    fi
    echo "$flags" > "$d/flags"
    for k in b c d e; do CFLAGS="$flags" sh "$p/$k/build.sh" "$d"; done
    extra=""
    if test -f "$p/j/j.c" && test "${SKIP_J:-0}" != 1; then
        cc $flags ${JFLAGS:-} -std=c11 -Wall -Wextra -Werror -c "$p/j/j.c" -o "$d/j.o"
        extra="-DWITH_J $d/j.o"
    fi
    cc $flags -std=c11 -Wall -Wextra -Werror "$p/standalone.c" $extra "$d"/*.a -o "$d/trial" -lm
done
