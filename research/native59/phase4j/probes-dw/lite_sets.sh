#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DW): lite's 32-64 MiB sets through lane R6FIX's probes-r6fix/r6fdiff.py (light mode, not
# changed) with NEW = lane DW's binary: the R6 frames verifier's out-of-sample set (oos, 51) and R6FIX's held-out set
# (ho, 65): every NEW frame is p4j-sf's or p4j-r5's as before, the same at 1 and 4 threads, and decodes exactly at
# 1 and 4 threads (and at 1-16 threads and with sf / r4g / rf where it differs from p4j-r6's). Rows in LOGDIR.
#   sh lite_sets.sh NEW LOGDIR [SET...]
H=$(cd "$(dirname "$0")/.." && pwd)
NEW=$1; L=$2; shift 2
for s in ${*:-oos ho}; do
  TMP=/private/tmp/claude-501/s/022577916842/scratchpad/dw/r6fd JOBS=2 THREADS="1 4" \
    nice -n 10 python3 -I "$H/probes-r6fix/r6fdiff.py" "$NEW" "$s" "$L/lite-$s.tsv" > "$L/lite-$s.err" 2>&1
  echo "$s rc=$? $(tail -n 1 "$L/lite-$s.err")"
done
echo "LITE SETS DONE"
