#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R10): new file, not Codex code. Machine-code checks of the round-10 integration
# (ROUND10.md section 5 step 2 and 3.0 "Object code"): p4j-r10 against lane SC's own build p4j-sc (the only lane with
# codec code), the same-session rebuilt base p4j-r10-b0 against p4j-r9, LC's and LS's builds against p4j-r9 (no codec
# change), and fncmp of every function p4j-r9 -> p4j-r10 and p4j-sc -> p4j-r10. Logs in probes-r10/logs/.
#   sh probes-r10/codecheck.sh
set -u
H=$(cd "$(dirname "$0")/.." && pwd -P)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
L=$H/probes-r10/logs
export TMPDIR=/private/tmp/claude-501/s/022577916842/scratchpad/R10
mkdir -p "$TMPDIR" "$L"
{
  for pair in "p4j-sc p4j-r10" "p4j-r9 p4j-r10-b0" "p4j-r9 p4j-lc" "p4j-r9 p4j-ls" "p4j-r9 p4j-r10"; do
    set -- $pair; sh "$H/probes-r6/textcmp.sh" "$B/$1" "$B/$2"
  done
} > "$L/textcmp.log" 2>&1
python3 -I "$H/probes-r7/fncmp_np.py" "$B/p4j-r9" "$B/p4j-r10" > "$L/fncmp-r9-r10.txt" 2>&1
python3 -I "$H/probes-r7/fncmp_np.py" "$B/p4j-sc" "$B/p4j-r10" > "$L/fncmp-sc-r10.txt" 2>&1
cat "$L/textcmp.log"
echo "== fncmp p4j-r9 -> p4j-r10 (not same):"; grep -v '^same ' "$L/fncmp-r9-r10.txt"
echo "== fncmp p4j-sc -> p4j-r10 (not same):"; grep -v '^same ' "$L/fncmp-sc-r10.txt"
