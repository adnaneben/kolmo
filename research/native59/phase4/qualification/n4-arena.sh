#!/bin/sh
# Compile a frozen N4 source archive without modifying its worktree.
set -eu
cd "$(dirname "$0")"
q=$PWD
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
rev=${1:-f6b161a98095a8775c3b1a36e0e7011625fdca81}
cd ../../../..
git archive "$rev" src/algo research/native59 > "$tmp/ref.tar"
tar xf "$tmp/ref.tar" -C "$tmp"
cd "$tmp/research/native59/phase4"
case ${2:-plain} in
    plain) set -- plain sampled; flag= ;;
    compare) set -- compare; flag=-DP4_COMPARE_ARENA ;;
    *) echo 'expected [commit] [plain|compare]' >&2; exit 2 ;;
esac
python3 "$q"/idle.py sh build.sh "$tmp/arena" "$q/arena.c" $flag
printf 'variant\tinput_B\tfiltered_B\tverified_literal_B\tframe_B\tenc_arena_B\tdec_arena_B\tenc_live_B\tdec_live_B\tmaxrss_after_enc_B\tmaxrss_after_dec_B\trelocation\tshort_arenas_refused\texact_roundtrip\n'
for v do
    python3 "$q"/idle.py "$tmp/arena" "$v"
done
