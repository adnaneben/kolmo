#!/bin/sh
# kjpg (codec 52) through the command line: the JPEG variants of tests/jpeg at -9 and -U.
#   sh tests/test_kjpg.sh build/kolmo tests/jpeg
# Every file must round-trip at both levels, with the same frame bytes on 1 and on 4 threads. The codec is used at
# ultra only, on files with a restart interval that pass the route's tests (kjpg_direct): those must be kjpg frames at
# -U, smaller than at -9, and never kjpg frames at -9; files without a restart interval, and files the codec does not
# cover, must take the normal path. A file with a restart interval that fails a test (the fast LZ pass shortens it, the
# kjpg stream is not far enough below that pass, or the planner stores the file at once) must come out as main writes
# it at -U: not a kjpg frame, and not larger.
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
for b in rst_rows rst_7b rst_1b prog_rst tran_opt_rst trunc_rst no_eoi sips_q70; do
    f="$J/$b.jpg"
    "$K" -U -c "$f" > a.kolmo; "$K" -9 -c "$f" > c.kolmo
    [ "$(wc -c < a.kolmo)" -lt "$(wc -c < c.kolmo)" ] || fail "$b: -U is not smaller than -9"
    "$K" -l a.kolmo | grep -q kjpg || fail "$b: -U frame is not listed as kjpg"
    if "$K" -l c.kolmo | grep -q kjpg; then fail "$b: -9 must not be a kjpg frame"; fi
done
echo "ok   files with a restart interval that pass the route's tests are kjpg frames at -U, smaller than -9; -9 does not use the codec"
for b in base420 prog444 gray q100 two_images arith_fallback damaged_dht garbage_only; do
    "$K" -U -c "$J/$b.jpg" > a.kolmo
    if "$K" -l a.kolmo | grep -q kjpg; then fail "$b: must not be a kjpg frame"; fi
done
echo "ok   files without a restart interval, or outside the codec's coverage, take the normal path"
# name:bytes of the -U frame main (44164f46) writes, for files with a restart interval that fail one of the route's
# tests. The fast LZ pass shortens the file by 5% or more, so the codec is not run: smooth_steps_rst (flat tiles;
# kjpg alone gives 368), cmyk_adobe (CMYK; kjpg alone gives 52656), prog_rst5b (progressive, a marker every 5 blocks;
# kjpg alone gives 4328, the price of not coding such files both ways). The kjpg stream is above 78% of that pass:
# damaged_rst_number (the codec stops at the damage; 4891). The planner stores the file at once: rst_opt_stored
# (optimised tables; kjpg alone gives 7003). The quantisation tables are all ones, so the gate leaves the file to the
# normal path: q100_rst (quality 100; kjpg alone gives 45113, 80.8% of the LZ pass and so above the bar: before the
# gate the codec ran and its pass was thrown away).
for e in smooth_steps_rst:307 cmyk_adobe:45796 prog_rst5b:6511 damaged_rst_number:5571 q100_rst:54892 rst_opt_stored:9091; do
    b=${e%%:*}; m=${e##*:}
    "$K" -U -c "$J/$b.jpg" > a.kolmo
    [ "$(wc -c < a.kolmo)" -le "$m" ] || fail "$b: -U frame of $(wc -c < a.kolmo | tr -d ' ') bytes is larger than main's $m"
    if "$K" -l a.kolmo | grep -q kjpg; then fail "$b: a kjpg frame, although the file fails the route's tests"; fi
done
"$K" -l a.kolmo | grep -q store || fail "rst_opt_stored: not a stored frame at -U"
echo "ok   restart-interval files that fail the route's tests are coded as on main at -U (no kjpg, not larger)"
# A block of 64 KiB or more whose first quarter already settles the LZ test (kjpg_lost: the whole reference pass is
# not run): cmyk_adobe with a comment segment of 30000 zero bytes after SOI, 108146 bytes, of which the first quarter
# through the LZ coder and the rest as it is come to 75.0%. Main (01248fb2) writes 45847 bytes at -U.
{ printf '\377\330\377\376\165\062'; dd if=/dev/zero bs=1000 count=30 2>/dev/null; tail -c +3 "$J/cmyk_adobe.jpg"; } > pad.jpg
[ "$(wc -c < pad.jpg | tr -d ' ')" = 108146 ] || fail "padded file: $(wc -c < pad.jpg | tr -d ' ') bytes, not 108146"
"$K" -U -T1 -c pad.jpg > a.kolmo; "$K" -U -T4 -c pad.jpg > b.kolmo
cmp -s a.kolmo b.kolmo || fail "padded file: 1 and 4 threads give different bytes"
[ "$(wc -c < a.kolmo)" -le 45847 ] || fail "padded file: -U frame of $(wc -c < a.kolmo | tr -d ' ') bytes is larger than main's 45847"
if "$K" -l a.kolmo | grep -q kjpg; then fail "padded file: a kjpg frame, although LZ shortens it"; fi
"$K" -d -c a.kolmo | cmp -s - pad.jpg || fail "padded file: round trip differs"
echo "ok   a large restart-interval file that LZ shortens in its first quarter is coded as on main at -U"
(cd "$J" && tar -cf "$T/all.tar" *.jpg)
"$K" -U -c all.tar > all.kolmo || fail "tar compress"
"$K" -d -c all.kolmo | cmp -s - all.tar || fail "tar round trip"
echo "ok   tar of the files round-trips at -U ($(wc -c < all.tar | tr -d ' ') -> $(wc -c < all.kolmo | tr -d ' '))"
