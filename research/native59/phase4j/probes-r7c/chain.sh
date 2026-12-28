#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code (after probes-r7m/chain.sh). Lane R7C's bench sessions:
# session 1 (1T, forward arm order) and session 2 (1T, reverse order) over p4j-r7 and the three R7C candidates
# (p4j-r7c: decoders 64-byte aligned, the default; p4j-r7c-a128: -DPJM_DEC_ALIGN_BYTES=128; p4j-r7c-a128o: 128 and an
# ld64 order file that puts the twelve decoders first in __text), all six presets each, the A/A arm p4j-r7c-aa (a byte
# copy of p4j-r7c) last in both; then 4T lite/mix/fast once (p4j-r7, p4j-r7c, A/A). Before each step it waits while an
# official timing runs (the quiet-window log's last line lacks " end ") and while load1 is 3 or more.
set -u
H=$(cd "$(dirname "$0")" && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
S=${R7C_TMP:-/private/tmp/claude-501/s/022577916842/scratchpad/r7c/bench}
gate() {
  while ! tail -1 $V/evidence/quiet-window.log | grep -q ' end '; do echo "# gate: timing running $(date -u +%H:%MZ)"; sleep 120; done
  while [ "$(uptime | sed 's/.*load averages*: //' | cut -d' ' -f1 | cut -d. -f1)" -ge 3 ]; do echo "# gate: load $(uptime | sed 's/.*load averages*: //') $(date -u +%H:%MZ)"; sleep 60; done
}
arms() { for b in "$@"; do for p in runs lite mix fast strong auto; do printf '%s-%s ' "$b" "$p"; done; done; }
rarms() { for b in "$@"; do for p in auto strong fast mix lite runs; do printf '%s-%s ' "$b" "$p"; done; done; }
mkdir -p $S
gate
THR=1 bash $H/session.sh $B/rows-p4j-r7c-1.tsv $S/s1 $(arms p4j-r7 p4j-r7c p4j-r7c-a128 p4j-r7c-a128o) $(arms p4j-r7c-aa) > $S/session1.log 2>&1
gate
THR=1 bash $H/session.sh $B/rows-p4j-r7c-2.tsv $S/s2 $(rarms p4j-r7c-a128o p4j-r7c-a128 p4j-r7c p4j-r7) $(rarms p4j-r7c-aa) > $S/session2.log 2>&1
gate
THR=4 bash $H/session.sh $B/rows-p4j-r7c-4t.tsv $S/s4 p4j-r7-lite p4j-r7-mix p4j-r7-fast p4j-r7c-lite p4j-r7c-mix p4j-r7c-fast \
  p4j-r7c-aa-lite p4j-r7c-aa-mix p4j-r7c-aa-fast > $S/session4.log 2>&1
echo CHAIN-DONE >> $S/session4.log
