#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DW): the round-6 review's tests (claude/p4j-r6-review, verify-r6-review/, copied untracked
# into this tree so that they build this tree's inverse.c / frame.c / pjm.c) on lane DW's code, with the base
# claude/p4j-r6fix (b56dd3a4, git archive in scratch) as BASE_TREE: verify.sh links sa ring guard, then fuzz.sh
# default, compact and ts. One log per test in LOGDIR.
#   sh review_tests.sh LOGDIR
H=$(cd "$(dirname "$0")/.." && pwd)
L=$1
BASE=/private/tmp/claude-501/s/022577916842/scratchpad/dw/basetree/research/native59/phase4j
QW=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
quiet() { while ! tail -n 1 "$QW" | grep -q " end "; do sleep 180; done; }
for t in links sa ring guard; do
  quiet
  sh "$H/verify-r6-review/verify.sh" "$BASE" $t > "$L/review-$t.log" 2>&1
  echo "$t rc=$?"
done
for v in default compact ts; do
  quiet
  sh "$H/verify-r6-review/fuzz.sh" "$BASE" $v > "$L/review-fuzz-$v.log" 2>&1
  echo "fuzz $v rc=$? $(tail -n 1 "$L/review-fuzz-$v.log")"
done
echo "REVIEW TESTS DONE"
