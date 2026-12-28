#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LC): copy of probes-r9/mkstage.sh with the scratch folder lc (was r9); nothing else changed.
# CLAUDE 2026-12-27 (lane R9): copy of probes-r8/mkstage.sh with the scratch folder r9 (was r8); nothing else changed.
# Round-9 names: r9 = the integrated build (base + HW), r9-b0 = the base 8e55f739 rebuilt in this session (control for
# image-page peaks), r9-aa = a byte copy of r9 (A/A arm).
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code (probes-r7/mkstage.sh for round 8). Integration helper: build the
# bench command line of one source tree with build.sh cli's native line (-O3 -mcpu=native -ffp-contract=off, default
# policy B4_PJM_MIX), so that the stage binaries of the stacking tables are built exactly as bench/bin/p4j-r7c was.
#   sh probes-r8/mkstage.sh COMMIT NAME [CFLAGS...]    tree of COMMIT (or WORK: the working tree) -> bench/bin/p4j-NAME
# Stage names of round 8: r8-b0 = the base ef762266 rebuilt in this session (control for image-page peaks: lane DC
# found that any freshly linked binary reads +16 KiB ru_maxrss against the long-used p4j-r7c), r8-s1 = +IL, r8-s2 =
# +BF, r8-s3 = +EL, r8 = +DC (the integrated build). The binary's sha256 depends on its file name (ad-hoc signature).
# Extra arguments go to cc before the sources (layout candidates only).
# Refuses to build while an official timing runs (quiet-window.log's last line has no " end ").
set -eu
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
BIN=${BIN_OUT:-$V/native-perf-20261217/bench/bin}   # BIN_OUT: another output folder (checks)
WRAP=$V/native-perf-20261217/bench/wrappers
S=/private/tmp/claude-501/s/022577916842/scratchpad/lc
c=$1; nm=$2; shift 2
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running: no build" >&2; exit 3; }
cd "$(dirname "$0")/../../../.."
T=$S/tree-$nm; rm -rf "$T"; mkdir -p "$T"
if [ "$c" = WORK ]; then   # the working tree as it is (layout candidates before they are committed)
    mkdir -p "$T/research/native59"; cp -R research/native59/phase4j "$T/research/native59/"; cp -R src "$T/"
else
    git archive "$c" research/native59/phase4j src | tar -x -C "$T"
fi
here=$T/research/native59/phase4j; root=$T
cd "$here"
cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX "$@" -I"$WRAP" -I"$here" -I"$root/src" \
    cli.c "$here/frame.c" "$here/sort.c" "$here/inverse.c" "$here/model/pjm.c" "$root/src/algo/krans.c" "$root/src/algo/par.c" \
    -lpthread -o "$BIN/p4j-$nm"
(cd "$BIN" && shasum -a 256 "p4j-$nm" | tee "p4j-$nm.sha256")
rm -rf "$T"
