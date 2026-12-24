#!/bin/sh
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. A source tree of one merge commit, for the checks after that
# merge while this worktree holds the final tree: research/native59 (phase4j and Codex's phase4b, which build.sh
# equiv's reference build needs), src/ (krans.c, par.c, headers) and tests/independence of COMMIT, extracted into DIR, so
# that DIR/research/native59/phase4j/build.sh works there ($root = DIR).
#   sh probes-r6/mktree.sh COMMIT DIR
set -eu
C=$1; D=$2
mkdir -p "$D"
cd "$(dirname "$0")/../../../.."
git archive "$C" research/native59 src tests/independence | tar -x -C "$D"
echo "tree $C in $D"
