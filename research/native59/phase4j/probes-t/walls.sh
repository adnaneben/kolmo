#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane T): new file, not Codex code. Step 3's wall-time check, alternating two binaries (A B A B
# ...) on each input: encode at KW_THREADS (default 4) with KW_POLICY (default 8), REPS rounds (default 5); prints
# per input the median wall of each and the ratio, and the load before and after. Not a bench.py speed claim (that
# is rows-p4j-t*.tsv); a quick look at the schedule's cost on the 32-64 MiB inputs.
#   sh walls.sh A B INPUT...
set -eu
A=$1 B=$2; shift 2
T=${TMP_T:-/private/tmp/claude-501/s/022577916842/scratchpad/t/walls}
mkdir -p "$T"
REPS=${REPS:-5}
echo "load before: $(uptime | sed 's/.*averages: //')"
for f in "$@"; do
    : > "$T/a"; : > "$T/b"
    i=0
    while [ $i -lt "$REPS" ]; do
        for which in a b; do
            bin=$A; [ $which = b ] && bin=$B
            /usr/bin/time -p env KW_POLICY="${KW_POLICY:-8}" KW_THREADS="${KW_THREADS:-4}" "$bin" c "$f" "$T/out" 2>&1 >/dev/null \
                | awk '/^real/{print $2}' >> "$T/$which"
        done
        i=$((i+1))
    done
    ma=$(sort -n "$T/a" | awk '{v[NR]=$1} END{print v[int((NR+1)/2)]}')
    mb=$(sort -n "$T/b" | awk '{v[NR]=$1} END{print v[int((NR+1)/2)]}')
    echo "$(basename "$f") A=$ma B=$mb B/A=$(echo "$mb $ma" | awk '{printf "%.3f", $1/$2}')"
done
rm -f "$T/out"
echo "load after: $(uptime | sed 's/.*averages: //')"
