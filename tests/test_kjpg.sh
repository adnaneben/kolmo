#!/bin/sh
# kjpg (codec 52) through the command line: the JPEG variants of tests/jpeg at -9 and -U.
#   sh tests/test_kjpg.sh build/kolmo tests/jpeg
# Every file must round-trip at both levels, with the same frame bytes on 1 and on 4 threads. The codec is used at
# ultra only, on files with a restart interval: those must be kjpg frames at -U, smaller than at -9, and never kjpg
# frames at -9; files without a restart interval, and files the codec does not cover, must take the normal path.
# Two files with a restart interval that the general model codes smaller than kjpg must come out no larger than main
# writes them at -U (the route keeps a kjpg stream without the general attempt only below a bar, kjpg_direct).
set -e
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
J=$(cd "$2" && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; cd "$T"
fail() { echo "FAIL: $*"; exit 1; }
n=0
for f in "$J"/*.jpg; do
    b=$(basename "$f")
    for lv in -9 -U; do
        "$K" $lv -T1 -c "$f" > a.kolmo || fail "$b $lv compress"
        "$K" $lv -T4 -c "$f" > b.kolmo || fail "$b $lv -T4 compress"
        cmp -s a.kolmo b.kolmo || fail "$b $lv: 1 and 4 threads give different bytes"
        "$K" -d -c a.kolmo > out.bin || fail "$b $lv decompress"
        cmp -s out.bin "$f" || fail "$b $lv: round trip differs"
    done
    n=$((n + 1))
done
echo "ok   $n files round-trip at -9 and -U, same bytes on 1 and 4 threads"
for b in rst_rows rst_7b rst_1b prog_rst prog_rst5b tran_opt_rst trunc_rst no_eoi sips_q70; do
    f="$J/$b.jpg"
    "$K" -U -c "$f" > a.kolmo; "$K" -9 -c "$f" > c.kolmo
    [ "$(wc -c < a.kolmo)" -lt "$(wc -c < c.kolmo)" ] || fail "$b: -U is not smaller than -9"
    "$K" -l a.kolmo | grep -q kjpg || fail "$b: -U frame is not listed as kjpg"
    if "$K" -l c.kolmo | grep -q kjpg; then fail "$b: -9 must not be a kjpg frame"; fi
done
echo "ok   files with a restart interval are kjpg frames at -U, smaller than -9; -9 does not use the codec"
for b in base420 prog444 gray q100 two_images arith_fallback damaged_dht garbage_only; do
    "$K" -U -c "$J/$b.jpg" > a.kolmo
    if "$K" -l a.kolmo | grep -q kjpg; then fail "$b: must not be a kjpg frame"; fi
done
echo "ok   files without a restart interval, or outside the codec's coverage, take the normal path"
# name:bytes of the -U frame main (44164f46) writes. smooth_steps_rst: flat tiles, where kjpg alone gives 368;
# cmyk_adobe: a CMYK file, where kjpg alone gives 52656.
for e in smooth_steps_rst:307 cmyk_adobe:45796; do
    b=${e%%:*}; m=${e##*:}
    "$K" -U -c "$J/$b.jpg" > a.kolmo
    [ "$(wc -c < a.kolmo)" -le "$m" ] || fail "$b: -U frame of $(wc -c < a.kolmo | tr -d ' ') bytes is larger than main's $m"
    if "$K" -l a.kolmo | grep -q kjpg; then fail "$b: kjpg was kept although the general model is smaller"; fi
done
echo "ok   restart-interval files the general model codes smaller are not larger than on main at -U"
(cd "$J" && tar -cf "$T/all.tar" *.jpg)
"$K" -U -c all.tar > all.kolmo || fail "tar compress"
"$K" -d -c all.kolmo | cmp -s - all.tar || fail "tar round trip"
echo "ok   tar of the files round-trips at -U ($(wc -c < all.tar | tr -d ' ') -> $(wc -c < all.kolmo | tr -d ' '))"
