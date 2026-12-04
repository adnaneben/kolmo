#!/bin/sh
# kjpg (codec 52) through the command line: the JPEG variants of tests/jpeg at -9 and -U.
#   sh tests/test_kjpg.sh build/kolmo tests/jpeg
# Every file must round-trip at both levels, with the same frame bytes on 1 and on 4 threads; a file the codec covers
# must be listed as a kjpg frame and be smaller than at level 7 (which never uses the codec); a tar of the files must
# round-trip too (members that start a block are coded by kjpg, the rest by the normal path).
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
for b in base420 prog444 gray rst_rows cmyk_adobe two_images trunc_base; do
    f="$J/$b.jpg"
    "$K" -9 -c "$f" > a.kolmo; "$K" -7 -c "$f" > c.kolmo
    [ "$(wc -c < a.kolmo)" -lt "$(wc -c < c.kolmo)" ] || fail "$b: -9 is not smaller than -7"
    "$K" -l a.kolmo | grep -q kjpg || fail "$b: -9 frame is not listed as kjpg"
done
echo "ok   covered files are kjpg frames at -9, smaller than -7"
for b in arith_fallback damaged_dht garbage_only; do
    "$K" -9 -c "$J/$b.jpg" > a.kolmo
    if "$K" -l a.kolmo | grep -q kjpg; then fail "$b: must not be a kjpg frame"; fi
done
echo "ok   files outside the codec's coverage take the normal path"
(cd "$J" && tar -cf "$T/all.tar" *.jpg)
"$K" -9 -c all.tar > all.kolmo || fail "tar compress"
"$K" -d -c all.kolmo | cmp -s - all.tar || fail "tar round trip"
echo "ok   tar of the files round-trips at -9 ($(wc -c < all.tar | tr -d ' ') -> $(wc -c < all.kolmo | tr -d ' '))"
