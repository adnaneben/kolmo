#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Lane LS's step-0 development measurements, one after another,
# each piece waiting until ok.sh accepts (no official timing, no quiet request, no other lane's final session), nice 10,
# one thread. Logs in probes-ls/logs/. Development hints only, not timing.
#   chain.sh stages | vab | ladder | split | cands | confirm
set -u
cd "$(dirname "$0")/.."
P=$(pwd -P)
B=$P/../../../build/p4j/ls
L=$P/probes-ls/logs
IN=/private/tmp/claude-501/s/022577916842/scratchpad/ls/in
F=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/levels-speed-20261216/files.tsv
export LS_SCRATCH=/private/tmp/claude-501/s/022577916842/scratchpad/ls
# and, for the sorter timings (stlv), load1 below LS_MAXLOAD (default 4: a timing taken above it is not a gate reading,
# plan/ROUND10.md 3.0); the first ladder at load 8-10 had A/A spreads up to 20% (logs/ladder-loaded.log)
waitok() { until probes-ls/ok.sh >/dev/null 2>&1; do sleep 20; done; }
waitq() { until probes-ls/ok.sh >/dev/null 2>&1 && awk -v m="${LS_MAXLOAD:-4}" '{exit !($2 < m)}' <(sysctl -n vm.loadavg); do sleep 20; done; }
stlv() { # stlv LOG ROUNDS REPS "ARMS" FILE...   (stage_lv.sh with SB_CAP 64 MiB, counted sort)
  local log=$1; shift
  waitq
  echo "# $(date -u +%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$log"
  SB_CAP=67108864 SB_COUNTED=1 bash probes-il/stage_lv.sh "$@" >> "$log" 2>&1
  echo "# end $(date -u +%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$log"
}
case $1 in
  stages)
    python3 -I probes-ls/stages_ls.py "$B/prof-r7c" "$F" "$L/stages-r7c.tsv" 2 8
    python3 -I probes-ls/stages_ls.py "$B/prof-r9" "$F" "$L/stages-r9-1.tsv" 2 8 10
    python3 -I probes-ls/stages_ls.py "$B/prof-r9" "$F" "$L/stages-r9-2.tsv" 2 10 8 ;;
  vab)
    for a in d96 d128 d192 d256 d128p64 d256p64 h1b w32 w128 w192 w128p64; do
      waitok; echo "== $a $(date -u +%TZ)"; nice -n 10 "$B/vabls_$a" 1 "$IN/webster_whole" "$IN/akiyo_whole" "$IN/fastq_whole" | tail -n 1
    done ;;
  ladder) # the prefix ladder, base and A/A arm, 2 rounds x 3 reps, one stage_lv run per file
    for nm in webster akiyo devstral fastq owiddb applegothic feather; do
      stlv "$L/ladder${LS_TAG:-}.log" 3 3 "$B/stage_ls0 $B/stage_ls0aa" $(grep "/${nm}_" "$IN/sizes.txt")
    done ;;
  split) # whole, halves, 32 MiB prefix: webster and the four held-out texts
    for nm in webster pfbtext pfctext bin8text wordmaplog; do
      stlv "$L/split.log" 2 3 "$B/stage_ls0 $B/stage_ls0aa" $(grep "/${nm}_" "$IN/split.txt")
    done ;;
  cands) # candidates (a)-(c) on webster's whole block, base and A/A in every group, 4 rounds x 3 reps
    for g in "d96 d128 d192" "d256 d128p64 d256p64" "h1b" "w32 w128 w192 w128p64"; do
      arms="$B/stage_ls0 $B/stage_ls0aa"; for a in $g; do arms="$arms $B/stage_$a"; done
      stlv "$L/cands.log" 4 3 "$arms" "$IN/webster_whole"
    done
    stlv "$L/cands.log" 4 3 "$B/stage_ls0 $B/stage_ls0aa $B/stage_ls0na $B/stage_lsx" "$IN/webster_whole" ;;
  vabcomb) waitok; nice -n 10 "$B/vabls_comb" 1 "$IN/webster_whole" "$IN/akiyo_whole" "$IN/fastq_whole" | tail -n 1 ;;
  confirm) # second round, the leaders and their combination: webster whole (gate) and the held-out texts (1% rule)
    for f in webster_whole pfbtext_whole pfctext_whole bin8text_whole wordmaplog_whole; do
      stlv "$L/confirm.log" 5 3 "$B/stage_ls0 $B/stage_ls0aa $B/stage_d256p64 $B/stage_h1b $B/stage_comb" "$IN/$f"
    done ;;
  gate) # the gate reading for comb (confirm at load 5-8 put it at the gate): webster whole, load1 below 4, two A/A arms
    LS_MAXLOAD=${LS_MAXLOAD:-4}
    stlv "$L/gate${LS_TAG:-}.log" 8 3 "$B/stage_ls0 $B/stage_comb $B/stage_ls0aa $B/stage_h1b" "$IN/webster_whole"
    stlv "$L/gate${LS_TAG:-}.log" 8 3 "$B/stage_h1b $B/stage_ls0aa $B/stage_comb $B/stage_ls0" "$IN/webster_whole" ;;
esac
