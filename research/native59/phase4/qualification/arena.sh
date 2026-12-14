#!/bin/sh
set -eu
cd "$(dirname "$0")"
q=$PWD
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd ../../phase3
python3 "$q"/idle.py sh build.sh "$tmp/arena" "$q/arena.c"
printf 'variant\tinput_B\tfiltered_B\tverified_literal_B\tframe_B\tenc_arena_B\tdec_arena_B\tenc_live_B\tdec_live_B\tmaxrss_after_enc_B\tmaxrss_after_dec_B\trelocation\tshort_arenas_refused\texact_roundtrip\n'
for v in plain sampled; do
    python3 "$q"/idle.py "$tmp/arena" "$v"
done
