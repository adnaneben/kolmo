#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only (copy of claude/p4j-dq's probes-dq/mkdq.sh with the tree
# changed to p4j-r9 = 895f715b and pjcyc dropped). Build one lane-SQ binary in scratch: the tree is p4j-r9's codec
# source (git archive of 895f715b: phase4j and src); mkprobe_sq.py's #ifdef'd edits are applied unless the first
# argument is "plain"; the bench command line is built with build.sh cli's native line (as probes-r9/mkstage.sh, the
# line that built bench/bin/p4j-r9: -O3 -mcpu=native -ffp-contract=off, default policy B4_PJM_MIX).
#   sh probes-sq/mksq.sh probe|plain NAME OUTDIR [CFLAGS...]  -> OUTDIR/p4j-NAME (+ .sha256)
# Extra CFLAGS (-DPJM_SEG_BYTES=..., -DSQ_K4, -DDQ_HT) go to cc before the sources. Refuses to build while an
# official timing runs (quiet-window.log's last line has no " end ") or while a bench session holds the machine
# (bench/locks/final-session.lock owned by another lane, or bench/locks/quiet-request present).
set -eu
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
LK=$V/native-perf-20261217/bench/locks
WRAP=$V/native-perf-20261217/bench/wrappers
S=/private/tmp/claude-501/s/022577916842/scratchpad/sq
mode=$1; nm=$2; out=$3; shift 3
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running: no build" >&2; exit 3; }
if [ -d "$LK/final-session.lock" ] && ! grep -q '^SQ' "$LK/final-session.lock/owner" 2>/dev/null; then
    echo "final-session.lock held by $(cat "$LK/final-session.lock/owner" 2>/dev/null): no build" >&2; exit 3; fi
[ -e "$LK/quiet-request" ] && { echo "quiet-request present: no build" >&2; exit 3; }
here0=$(cd "$(dirname "$0")" && pwd)
cd "$here0/../../../.."
T=$S/tree-$nm; rm -rf "$T"; mkdir -p "$T"
git archive 895f715b research/native59/phase4j src | tar -x -C "$T"
here=$T/research/native59/phase4j; root=$T
[ "$mode" = probe ] && python3 "$here0/mkprobe_sq.py" "$here"
mkdir -p "$out"
cd "$here"
nice -n 10 cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX "$@" -I"$WRAP" -I"$here" -I"$root/src" \
    cli.c "$here/frame.c" "$here/sort.c" "$here/inverse.c" "$here/model/pjm.c" "$root/src/algo/krans.c" "$root/src/algo/par.c" \
    -lpthread -o "$out/p4j-$nm"
(cd "$out" && shasum -a 256 "p4j-$nm" | tee "p4j-$nm.sha256")
rm -rf "$T"
