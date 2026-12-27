#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R9): new file, not Codex code. Lane HW's headline re-measured on the INTEGRATED tree (a plain
# merge once silently lost a lane's saving): lane DC's pjlpair (paired in-process A/B of the fast model decoder, built by
# probes-hw/mkpair_hw.sh) with copy A = the base's pjm.c (claude/p4j-r8 8e55f739) and copy B = this tree's pjm.c
# (fwd), the copies swapped (rev), and base against base (aa); modes t (column), p (plain links), c (compact links);
# the 33 mkbwt.sh strings of scratchpad/bwt; ROUNDS pairs each (default 5). Effect = (fwd - rev) / 2, as lane HW's
# gates (probes-hw/gate.sh). Development measurement (no lock); the load is written into every log.
#   sh probes-r9/headline_hw.sh [ROUNDS]     logs probes-r9/logs/headline-hw-{t,p,c}-{fwd,rev,aa}.tsv, headline-hw.sum
set -eu
here=$(cd "$(dirname "$0")" && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
S=/private/tmp/claude-501/s/022577916842/scratchpad/r9/hl
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/bwt
L=$here/logs
rounds=${1:-5}
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running" >&2; exit 3; }
mkdir -p "$S"
git -C "$here" show 8e55f739:research/native59/phase4j/model/pjm.c > "$S/pjm_base.c"
cp "$here/../model/pjm.c" "$S/pjm_new.c"
# the copies must sit beside model/ headers: mkpair_hw.sh compiles them with -I model
sh "$here/../probes-hw/mkpair_hw.sh" "$S/pair_fwd" "$S/pjm_base.c" "$S/pjm_new.c"
sh "$here/../probes-hw/mkpair_hw.sh" "$S/pair_rev" "$S/pjm_new.c" "$S/pjm_base.c"
sh "$here/../probes-hw/mkpair_hw.sh" "$S/pair_aa" "$S/pjm_base.c" "$S/pjm_base.c"
cd "$BWT"
set -- $(ls | grep -v '\.idx$')
: > "$L/headline-hw.sum"
for m in t p c; do
  for arm in fwd rev aa; do
    out="$L/headline-hw-$m-$arm.tsv"
    echo "# start $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)" > "$out"
    nice -n 10 "$S/pair_$arm" fast "$m" "$rounds" "$@" >> "$out" 2>&1
    echo "# end $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)" >> "$out"
    printf '%s\t%s\t%s\n' "$m" "$arm" "$(grep '^TOTAL' "$out" | cut -f3-8)" >> "$L/headline-hw.sum"
  done
done
cat "$L/headline-hw.sum"
