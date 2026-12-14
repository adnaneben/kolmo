#!/bin/sh
set -eu
mkdir -p tmp
run_checks() {
    suffix=$1
    shift
    sh idle.sh cc -std=c11 -Wall -Wextra -Werror -pedantic "$@" \
        selftest.c -o "tmp/check-$suffix"
    sh idle.sh "tmp/check-$suffix" > "tmp/$suffix.bin"
    sh idle.sh python3 selftest.py "tmp/$suffix.bin"
}
run_checks opt -O3
run_checks sanitize -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
cmp tmp/opt.bin tmp/sanitize.bin
