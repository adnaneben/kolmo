#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-23 (lane SF): new file, test only. The inputs on which lane S's mask_walk() fell back (both checks'
# and new ones, gen_sf.py), each: which walk every inverse took (the review's probe.c, built from this tree), then
# decode cycles at one thread of p4j-r4g, p4j-s and the candidate (cyc3.sh, min of REPS, frames compared).
#   fallback_inputs.sh OUTDIR [REPS] [POLICIES]
set -u
H=$(cd "$(dirname "$0")" && pwd -P)
P=$(cd "$H/.." && pwd -P)
ROOT=$(cd "$P/../../.." && pwd -P)
O=$1; REPS=${2:-7}; POL=${3:-7 10}
T=${T:-/private/tmp/claude-501/s/022577916842/scratchpad/sf/in2}
PROBE=${PROBE:-/private/tmp/claude-501/s/022577916842/scratchpad/sf/bin/probe}
I=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
DK=$I/impact/corpus/dev/text__dickens
mkdir -p "$O" "$T"
M=1048576
head -c 17000000 "$I/corpus/webster" > "$T/web17m"
head -c 30000000 "$I/corpus/webster" > "$T/web30m"
gen() { [ -f "$T/$1" ] || { shift; python3 -I "$H/gen_sf.py" "$@"; }; }
L=""
# the review's real frames (gen_s.py placed = gen_sf.py placed with R 8) and more run lengths and seeds
for G in 300000 400000 450000 500000 600000 700000; do for sd in 0 1; do
    gen pl$G.$sd placed $G $sd "$DK" 8 "$T/pl$G.$sd"; L="$L pl$G.$sd"; done; done
for G in 300000 500000; do gen pall$G placedall $G 0 "$DK" 8 "$T/pall$G"; L="$L pall$G"; done
for G in 300000 700000; do gen pl16_$G placed $G 0 "$T/web17m" 16 "$T/pl16_$G"; L="$L pl16_$G"; done
gen pall16_500000 placedall 500000 0 "$T/web17m" 16 "$T/pall16_500000"; L="$L pall16_500000"
# the equivalence check's period-128 input and periodic strings at 3 to 64 MiB
for p in 64 128 256 1000; do for n in 3145728 17825792 34603008 67108864; do
    gen per${p}_$n period $p $n 7 "$T/per${p}_$n"; L="$L per${p}_$n"; done; done
for p in 64 128; do for n in 3145728 8912896 17825792 34603008 67108864; do
    gen pmod${p}_$n pmod $p $n "$T/pmod${p}_$n"; L="$L pmod${p}_$n"; done; done
# ruler clusters: K equal runs closed by different bytes, in text
for K in 4 8; do for G in 300000 700000; do
    gen rk${K}_$G.8m runsk $K $G "$T/web17m" $((8*M)) "$T/rk${K}_$G.8m"; L="$L rk${K}_$G.8m"
    gen rk${K}_$G.20m runsk $K $G "$T/web30m" $((20*M)) "$T/rk${K}_$G.20m"; L="$L rk${K}_$G.20m"; done; done
for f in $L; do for p in $POL; do
    echo "$f p=$p $("$PROBE" $p "$T/$f" 1 | tr '\n' ' ')" >> "$O/probe.log"
    sh "$H/cyc3.sh" $p "$T/$f" "$REPS" >> "$O/cyc.log" 2>&1
done; done
echo "fallback_inputs: done ($(echo $L | wc -w) inputs)"
