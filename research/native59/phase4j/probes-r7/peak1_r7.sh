#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): copy of probes-dw/peak1.sh with the scratch folder r7/.
# CLAUDE 2026-12-25 (lane DW): one file's one-thread decoder peak, binaries alternated K times (default 5): the frame
# is written by the first binary at POLICY; every binary decodes it under /usr/bin/time -l; prints max RSS and peak
# footprint (bytes) per run.
#   sh peak1.sh FILE POLICY BIN... [K=5 THREADS=1]
F=$1; P=$2; shift 2
S=/private/tmp/claude-501/s/022577916842/scratchpad/r7/pk1.$$
mkdir -p "$S"
KW_THREADS=1 KW_POLICY=$P "$1" c "$F" "$S/x.p" > /dev/null 2>&1 || { echo "encode failed"; exit 1; }
k=0
while [ $k -lt "${K:-5}" ]; do
  for b in "$@"; do
    KW_THREADS=${THREADS:-1} /usr/bin/time -l "$b" d "$S/x.p" "$S/x.d" > /dev/null 2> "$S/t"
    cmp -s "$F" "$S/x.d" && ok=ok || ok=BAD
    echo "$(basename "$b") $ok rss $(awk '/maximum resident/ {print $1}' "$S/t") fp $(awk '/peak memory footprint/ {print $1}' "$S/t")"
  done
  k=$((k+1))
done
rm -rf "$S"
