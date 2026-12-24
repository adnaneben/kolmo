#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane M1): new file, not Codex code. The base proofs of plan/ROUND6.md that are build.sh targets,
# one after another, each into its own log in OUTDIR: equiv, suite, ttest, ttest big (expected to abort as R5.md
# section 6 documents: build.sh ttest's binary run with the argument big), damage (ASan+UBSan, DAMAGE_FILES as round 4). Waits for the quiet window before each.
#   sh probes-m1/baseproofs.sh OUTDIR
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
OUT=$1; mkdir -p "$OUT"
QW=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
export DAMAGE_FILES="$V/impact/corpus/dev-small/xml__silesia-xml-1m $V/impact/corpus/dev/audio__esc50-1-100032 $V/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"
cd "$here"
for t in equiv suite ttest ttest_big damage; do
    while ! tail -n 1 "$QW" | grep -q " end "; do sleep 180; done
    f=$(echo "$t" | tr ' ' _)
    echo "start $t $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" > "$OUT/$f.log"
    if [ "$t" = ttest_big ]; then nice -n 10 "$here/../../../build/p4j/ttest" big >> "$OUT/$f.log" 2>&1
    else bash build.sh $t >> "$OUT/$f.log" 2>&1; fi
    echo "rc=$? end $(date -u +%FT%TZ)" >> "$OUT/$f.log"
done
echo "BASEPROOFS DONE" > "$OUT/done"
