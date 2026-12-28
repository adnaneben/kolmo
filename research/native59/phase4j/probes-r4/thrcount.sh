#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4): new file, not Codex code. Oversubscription probe: runs one command in the background
# and samples its threads every 5 ms with `ps -M` (macOS): prints the largest number of threads that existed at one
# time and the largest number in state R (running or runnable) at one time, beside the main thread. A sampler can
# miss short-lived threads, so this is evidence, not a proof; the code-level argument is in lanes/R4.md.
#   thrcount.sh CMD...        (environment, e.g. KW_THREADS, is passed through)
"$@" &
pid=$!
maxt=0; maxr=0
while kill -0 $pid 2>/dev/null; do
    s=$(ps -M -p $pid 2>/dev/null | awk 'NR==2{n++; if($5 ~ /^R/) r++} NR>2{n++; if($3 ~ /^R/) r++} END{printf "%d %d", n, r}')
    t=${s% *}; r=${s#* }
    [ -n "$t" ] && [ "$t" -gt $maxt ] && maxt=$t
    [ -n "$r" ] && [ "$r" -gt $maxr ] && maxr=$r
    sleep 0.005
done
wait $pid; rc=$?
echo "threads_max=$maxt running_max=$maxr rc=$rc"
