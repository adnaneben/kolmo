#!/bin/sh
# Run after build.sh and suite.py layouts/proof. Only the overlay is sanitized.
set -eu
p=research/native59/phase4g/pdf
w=${1:?scratch path}
export TMPDIR="$w"
cc -O1 -g -ffp-contract=off -fno-omit-frame-pointer -fsanitize=address,undefined \
    -fno-sanitize-recover=all -std=c11 -Wall -Wextra -Werror -DOVERLAY \
    -I"$p" -I"$w/main/src/algo" -I"$w/main/src" "$w/overlay.c" \
    "$w/main/build/libkolmo.a" -lpthread -lm -o "$w/sanitized"
export ASAN_OPTIONS=halt_on_error=1:detect_leaks=0
export UBSAN_OPTIONS=halt_on_error=1
python3 -B "$p/suite.py" "$w" sanitize
