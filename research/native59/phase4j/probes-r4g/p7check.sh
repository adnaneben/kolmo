#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4G): new file, not Codex code. Proof (a) of lanes/R4G.md: lane P's P7 is disabled, so on
# the R4F verifier's P7 and P3 inputs (verify-r4f/gen.py, copied as vgen.py) and on the four-file and webster+akiyo
# 64 MiB inputs (probes-p/mk64.py) every frame must be byte-identical to bench/bin/p4j-r3's, written at 1 and at 4
# threads, and decode exactly at 1 and 4 threads. p4j-r4f's frame is written too, to show where P7 had changed it.
#   p7check.sh NEWBIN NAME...      NAME: hex-N fqfa-N csvjson-N sig-N-AMP mixq-N (vgen.py), four16, wa-N (mk64.py)
# One line per input and policy (POLICIES, default 7 8 9 10 11) on stdout.
set -u
NEW=$1; shift
H=$(cd "$(dirname "$0")/.." && pwd -P)
BIN=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
POLICIES=${POLICIES:-7 8 9 10 11}
for name in "$@"; do
    T=${TMPBASE:-/private/tmp/claude-501/s/022577916842/scratchpad/r4g/p7}/$name; mkdir -p "$T"; in=$T/in
    case "$name" in
        four*|wa-*) python3 -I "$H/probes-p/mk64.py" "$name" "$in" ;;
        sig-*) a=${name#sig-}; python3 -I "$H/probes-r4g/vgen.py" sig "${a%-*}" "${a#*-}" "$in" ;;
        *) python3 -I "$H/probes-r4g/vgen.py" "${name%-*}" "${name#*-}" "$in" ;;
    esac || { echo "GEN FAIL $name"; continue; }
    n=$(wc -c < "$in" | tr -d ' ')
    for p in $POLICIES; do
        KW_POLICY=$p KW_THREADS=1 "$BIN/p4j-r3" c "$in" "$T/r3"
        KW_POLICY=$p KW_THREADS=1 "$BIN/p4j-r4f" c "$in" "$T/r4f"
        KW_POLICY=$p KW_THREADS=1 "$NEW" c "$in" "$T/g1"
        KW_POLICY=$p KW_THREADS=4 "$NEW" c "$in" "$T/g4"
        s1=DIFF; cmp -s "$T/r3" "$T/g1" && s1=SAME
        s4=DIFF; cmp -s "$T/r3" "$T/g4" && s4=SAME
        sf=r4f=r3; cmp -s "$T/r3" "$T/r4f" || sf=r4f!=r3
        d1=FAIL; KW_THREADS=1 "$NEW" d "$T/g1" "$T/o" && cmp -s "$T/o" "$in" && d1=ok
        d4=FAIL; KW_THREADS=4 "$NEW" d "$T/g1" "$T/o" && cmp -s "$T/o" "$in" && d4=ok
        printf '%s\tn=%s\tp%s\tr3=%s\tr4f=%s\tnew=%s\tnew1T_vs_r3=%s\tnew4T_vs_r3=%s\t%s\tdec1T=%s\tdec4T=%s\n' "$name" "$n" "$p" \
            "$(wc -c < "$T/r3" | tr -d ' ')" "$(wc -c < "$T/r4f" | tr -d ' ')" "$(wc -c < "$T/g1" | tr -d ' ')" "$s1" "$s4" "$sf" "$d1" "$d4"
        rm -f "$T/r3" "$T/r4f" "$T/g1" "$T/g4" "$T/o"
    done
    rm -rf "$T"
done
