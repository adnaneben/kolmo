#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D2, R6-LMS probe): new file. Runs the probe's check and timings.
#   sh run.sh check       r6l check on the 30 panel files (first 32 MiB, plus three slices each) and the generated kinds
#   sh run.sh san         r6l_san check on the panel files of at most 4 MB and the generated kinds
#   sh run.sh time [REPS] the three arms below on the six largest panel files (first 32 MiB) and on the generated kinds
#                         at 32 MiB: substring mode (mkqs), substring mode with the key buffer (R6L_CACHE=1), and the
#                         plan's suffix route as a lower bound (R6L_SUFFIX=96, with the key buffer). Load before and
#                         after each arm. REPS default 3.
# Set R6L_CACHE=1 for check / san to check the key-buffer variant. The panel list is the bench's (panel-quick.tsv and
# panel-rest.tsv; never the sealed corpus).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
bench=${PJ_BENCH:-$HOME/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench}
bin=$root/build/p4j
files=$(cat "$bench/panel-quick.tsv" "$bench/panel-rest.tsv" | cut -f4)
load() { echo "# $1 $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"; }
case ${1:-check} in
    check) # shellcheck disable=SC2086
           nice -n 10 "$bin/r6l" check $files ;;
    time)  reps=${2:-3}
           big=$(cat "$bench/panel-quick.tsv" "$bench/panel-rest.tsv" | sort -t"$(printf '\t')" -k3 -n -r | head -6 | cut -f4)
           for arm in "substring" "substring-keybuffer R6L_CACHE=1" "suffix-bound-96 R6L_CACHE=1 R6L_SUFFIX=96"; do
               name=${arm%% *}
               envs=$(echo "$arm" | cut -s -d' ' -f2-)
               load "arm $name start"
               # shellcheck disable=SC2086
               env $envs "$bin/r6l" time "$reps" $big
               # shellcheck disable=SC2086
               env $envs "$bin/r6l" timegen "$reps" 33554432
               load "arm $name end"
           done ;;
    san)   small=$(cat "$bench/panel-quick.tsv" "$bench/panel-rest.tsv" | awk -F'\t' '$3 <= 4194304 {print $4}')
           # shellcheck disable=SC2086
           nice -n 10 "$bin/r6l_san" check $small ;;
esac
