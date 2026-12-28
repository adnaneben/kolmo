#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): copy of probes-r10/mkstage.sh with the scratch folder m1 (was R10) and one addition: an
# optional third argument FILE, the name the binary is linked under. Why: the ad-hoc signature carries the link name
# (codesign Identifier), so a different name changes the __LINKEDIT bytes and can move a page; to compare peaks the
# same-session rebuild of the base and the lane's build are both linked as p4j-r10m1 (in separate folders) and then
# copied (a copy keeps the bytes). Nothing else changed.
# History: CLAUDE 2026-12-27 (lane R10): copy of probes-sc/mkstage.sh with the scratch folder R10 (was sc).
# CLAUDE 2026-12-27 (lane SC): copy of probes-r9/mkstage.sh with the scratch folder sc (was r9), the build under nice 10,
# and one more refusal: while bench/locks/quiet-request exists (another lane's FINAL session). Nothing else changed.
#   sh probes-r10m1/mkstage.sh COMMIT NAME [FILE]   tree of COMMIT (or WORK: the working tree) -> $BIN_OUT/FILE
#                                                   (default bench/bin/p4j-NAME); FILE defaults to p4j-NAME
# History of the original: CLAUDE 2026-12-26 (lane R8): build the bench command line of one source tree with build.sh
# cli's native line (-O3 -mcpu=native -ffp-contract=off, default policy B4_PJM_MIX), so that stage binaries are built
# exactly as bench/bin/p4j-r7c was. The binary's sha256 depends on its file name (ad-hoc signature).
set -eu
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
BIN=${BIN_OUT:-$V/native-perf-20261217/bench/bin}   # BIN_OUT: another output folder (checks, held-name builds)
WRAP=$V/native-perf-20261217/bench/wrappers
S=/private/tmp/claude-501/s/022577916842/scratchpad/m1
c=$1; nm=$2; fn=${3:-p4j-$nm}
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running: no build" >&2; exit 3; }
[ ! -e "$V/native-perf-20261217/bench/locks/quiet-request" ] || { echo "quiet-request present: no build" >&2; exit 3; }
[ ! -e "$V/native-perf-20261217/bench/locks/final-session.lock" ] || { echo "final-session.lock present: no build" >&2; exit 3; }
cd "$(dirname "$0")/../../../.."
T=$S/tree-$nm; rm -rf "$T"; mkdir -p "$T"
if [ "$c" = WORK ]; then   # the working tree as it is (candidates before they are committed)
    mkdir -p "$T/research/native59"; cp -R research/native59/phase4j "$T/research/native59/"; cp -R src "$T/"
else
    git archive "$c" research/native59/phase4j src | tar -x -C "$T"
fi
here=$T/research/native59/phase4j; root=$T
cd "$here"
mkdir -p "$BIN"
nice -n 10 cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX -I"$WRAP" -I"$here" -I"$root/src" \
    cli.c "$here/frame.c" "$here/sort.c" "$here/inverse.c" "$here/model/pjm.c" "$root/src/algo/krans.c" "$root/src/algo/par.c" \
    -lpthread -o "$BIN/$fn"
(cd "$BIN" && shasum -a 256 "$fn" | tee "$fn.sha256")
rm -rf "$T"
