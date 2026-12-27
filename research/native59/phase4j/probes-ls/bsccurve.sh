#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. bsc 3.4.0 (Homebrew, as installed; documented switches only) as a
# second reference for the block-size curve (plan/ROUND10.md lane LS step 0): encode cycles per input byte of whole files
# at block sizes -b4 .. -b48 (MB; -b48 holds webster and akiyo in one block), with bsc's default preprocessing and with
# -p (no preprocessing: the block sort and the entropy coder only). /usr/bin/time -l, REPS runs per setting, settings
# alternated per rep; rows: file, switch, rep, cycles, instructions, ru_maxrss, out bytes, load1. Runs inside lane LS's
# final-session slot (it times rivals).
#   bsccurve.sh OUT.tsv REPS FILE...
set -u
cd "$(dirname "$0")"
OUT=$1; REPS=$2; shift 2
T=/private/tmp/claude-501/s/022577916842/scratchpad/ls/bsc.out
SW="-b4 -b8 -b16 -b25 -b32 -b48 -b4p -b8p -b16p -b25p -b32p -b48p"
for f in "$@"; do
  for r in $(seq 1 "$REPS"); do
    for s in $SW; do
      ./ok.sh >/dev/null || { echo "ok.sh refused; stopped"; exit 1; }
      e=$( { /usr/bin/time -l /opt/homebrew/bin/bsc e "$f" "$T" "$s" >/dev/null; } 2>&1 )
      cyc=$(echo "$e" | awk '/cycles elapsed/{print $1}'); ins=$(echo "$e" | awk '/instructions retired/{print $1}')
      rss=$(echo "$e" | awk '/maximum resident set size/{print $1}')
      printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$(basename "$f")" "$s" "$r" "$cyc" "$ins" "$rss" "$(stat -f %z "$T")" \
        "$(sysctl -n vm.loadavg | awk '{print $2}')" >> "$OUT"
    done
  done
done
rm -f "$T"
