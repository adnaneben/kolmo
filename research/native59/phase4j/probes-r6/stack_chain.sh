#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. The stacking sessions of the round-6 integration (not the
# final quiet session R6-measure, which a separate step runs after the verifiers).
#   1T: bench.py BENCH_REPS=3, KW_THREADS=1, 30 panel files, arms alternated file by file (probes-v/bench_alt.sh, order
#       reversed on every other file), two sessions in opposite arm orders. Per preset (lite, mix, fast): p4j-rf (base),
#       p4j-r6p0 (P0), p4j-r6-s1 (+M1), p4j-r6-s2 (+E1; +D2 is the same code), p4j-r6-s4 (+D1), p4j-r6 (+G2), lane D1's
#       own p4j-d1 (D1 alone; D2 alone = p4j-r6p0's code) and the A/A arm p4j-r6p0-X-aa-r6; plus c18 once.
#   4T: probes-e1/pw_e1.py (median of 5 per file and arm, /usr/bin/time; encode and decode), presets 8 9 10, the same
#       stage binaries, c18 and the A/A arm p4j-r6p0-fast-aa; two sessions (PW_REV=1 for the second).
# Every step waits for the quiet-window log to end in " end ".
#   bash stack_chain.sh            (rows into bench/rows-p4j-r6-stack-{1,2}.tsv and bench/peaks-p4j-r6-stack-T4{a,b}.tsv)
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
H=/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_9f513b26-bba-7/research/native59/phase4j
S=/private/tmp/claude-501/s/022577916842/scratchpad/r6
L=$H/probes-r6/logs
mkdir -p $S $L
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window $(date -u +%FT%TZ)"; sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
arms_fwd=()
for p in lite mix fast; do
  arms_fwd+=(p4j-rf-$p p4j-r6p0-$p p4j-r6-s1-$p p4j-r6-s2-$p p4j-r6-s4-$p p4j-r6-$p p4j-d1-$p p4j-r6p0-$p-aa-r6)
done
arms_fwd+=(c18)
arms_rev=(); for ((i=${#arms_fwd[@]}-1;i>=0;i--)); do arms_rev+=("${arms_fwd[i]}"); done
for k in 1 2; do
  qw
  if [ $k = 1 ]; then arms=("${arms_fwd[@]}"); else arms=("${arms_rev[@]}"); fi
  echo "bench session $k start $(date -u +%FT%TZ) load $(ld)"
  cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$H/probes-v/bench_alt.sh" "$B" \
      "$B/rows-p4j-r6-stack-$k.tsv" "$S/bench-$k" "${arms[@]}" 2> "$L/stack-bench-$k.log"
  echo "bench session $k end $(date -u +%FT%TZ) load $(ld)"
done
PWA="rf=$B/bin/p4j-rf r6s1=$B/bin/p4j-r6-s1 r6s2=$B/bin/p4j-r6-s2 r6s4=$B/bin/p4j-r6-s4 r6=$B/bin/p4j-r6"
for k in a b; do
  qw
  rev=0; [ $k = b ] && rev=1
  echo "pw 4T session $k start $(date -u +%FT%TZ) load $(ld)"
  PW_PRESETS="8 9 10" PW_ARMS="$PWA" PW_DEC=1 PW_RUNS=5 PW_REV=$rev nice -n 0 python3 -I "$H/probes-e1/pw_e1.py" 4 \
      "$B/peaks-p4j-r6-stack-T4$k.tsv" "$S/pw-$k" > "$L/stack-pw4-$k.log" 2>&1
  echo "pw 4T session $k end $(date -u +%FT%TZ) load $(ld) rc=$?"
done
echo "STACK CHAIN DONE $(date -u +%FT%TZ)"
