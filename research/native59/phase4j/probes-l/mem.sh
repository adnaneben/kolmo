#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md).
# lane L: mem.sh BIN POLICY INPUT THREADS... : encode at 1 thread (frame kept as INPUT.POLICY.BINNAME.kwb), then
# decode at each thread count; prints peak footprint (MiB) and wall seconds for encode and each decode, and checks
# the round trip.
bin=$1; pol=$2; in=$3; shift 3
f=$in.$pol.$(basename $bin).kwb
o=$in.out.$$
pk() { grep -E 'peak memory footprint' "$1" | awk '{printf "%.1f", $1/1048576}'; }
wl() { grep -E ' real ' "$1" | awk '{print $1}'; }
KW_POLICY=$pol KW_THREADS=1 /usr/bin/time -l $bin c $in $f 2> $o.t || { echo encode failed; exit 1; }
line="$(basename $bin) p$pol $(basename $in) frame=$(stat -f %z $f) enc1T=$(pk $o.t)MiB/$(wl $o.t)s"
for t in "$@"; do
    KW_THREADS=$t /usr/bin/time -l $bin d $f $o 2> $o.t || { echo decode failed t=$t; exit 1; }
    cmp -s $o $in || { echo MISMATCH t=$t; exit 1; }
    line="$line dec${t}T=$(pk $o.t)MiB/$(wl $o.t)s"
done
rm -f $o $o.t
echo "$line"
