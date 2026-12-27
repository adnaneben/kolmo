#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only. Decoder peaks with the binary's NAME held fixed. The bench binary p4j-hw (and
# its copy p4j-hw-aa) start every process one 16 KiB page higher in ru_maxrss than p4j-r8, even for a run that only
# prints an error (no decode); the same source linked as `p4j-r8` (or as `cLK`) does not. ld64 writes the output
# file's name into the ad-hoc code signature, so the image differs by name. This script compares the decoders with the
# name fixed: HW's code linked as OUT/p4j-r8 (mkcand.sh) against bench/bin/p4j-r8, fast frames of the 30 panel files
# (written by bench/bin/p4j-r8, KW_POLICY=10, threads T), each decoded 3 times by each (alternated), max ru_maxrss and
# max peak footprint, output checked with cmp.
#   rssname.sh OUT THREADS
set -u
H=$(cd "$(dirname "$0")/.." && pwd -P)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
O=$1; T=$2
mkdir -p "$O"
[ -x "$O/p4j-r8" ] || (cd "$H" && nice -n 10 sh probes-r7c/mkcand.sh . "$O/p4j-r8" "")
printf 'file\tbase_rss\thw_rss\tbase_fp\thw_fp\n'
grep -hv '^#' "$B/panel-quick.tsv" "$B/panel-rest.tsv" | while IFS=$'\t' read -r fam kind n f; do
  [ -n "$f" ] || continue
  KW_POLICY=10 KW_THREADS=$T "$B/bin/p4j-r8" c "$f" "$O/f.kw" || { echo "ENC FAIL $f"; continue; }
  br=0; hr=0; bf=0; hf=0
  for i in 1 2 3; do
    for side in base hw; do
      bin="$B/bin/p4j-r8"; [ $side = hw ] && bin="$O/p4j-r8"
      out=$(KW_THREADS=$T /usr/bin/time -l "$bin" d "$O/f.kw" "$O/f.out" 2>&1)
      cmp -s "$O/f.out" "$f" || echo "DECODE MISMATCH $side $f"
      r=$(echo "$out" | awk '/maximum resident/{print $1}'); p=$(echo "$out" | awk '/peak memory footprint/{print $1}')
      if [ $side = base ]; then [ $r -gt $br ] && br=$r; [ $p -gt $bf ] && bf=$p; else [ $r -gt $hr ] && hr=$r; [ $p -gt $hf ] && hf=$p; fi
    done
  done
  printf '%s\t%s\t%s\t%s\t%s\n' "$(basename "$f")" $br $hr $bf $hf
done
rm -f "$O/f.kw" "$O/f.out"
