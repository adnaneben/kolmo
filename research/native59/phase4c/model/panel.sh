#!/bin/sh
# Run from this folder. All tools and codecs run one at a time.
set -eu
root=../../../..
tests=$root/tests/independence
mkdir -p tmp
sh idle.sh cc -std=c11 -O3 -Wall -Wextra -Werror -pedantic -fPIC -shared \
    model.c -o tmp/model.so
sh idle.sh cc -std=gnu11 -O3 -fPIC -shared -I"$tests" -I"$root/src" \
    baseline.c "$tests"/impl_ref.c "$tests"/inputs.c \
    "$root"/src/codecs/bwt_stream.c "$root"/src/algo/sais/sais.c \
    "$root"/src/algo/lzp.c "$root"/src/algo/qlfc.c "$root"/src/algo/par.c \
    -lpthread -o tmp/baseline.so
sh idle.sh python3 panel.py
