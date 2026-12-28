#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R10): new file, not Codex code. R9 record finding 5: the R7 review harness
# (verify-r7-review/verify.sh on branch claude/p4j-r7-review, another lane's ref, not edited) fails to link against a
# base tree from claude/p4j-r8 on, because lane BF's extern b4_forward_col_counted() is defined by both sort.c copies.
# R9 kept the fix as probes-r9/verify-r7-review-r8base.patch and SC applied it with sed; this script makes it
# repeatable: it writes DIR = this tree (git archive HEAD of research/native59, src, tests/independence), adds
# verify-r7-review/ and verify-r9-review/ from their review branches, and renames b4_forward_col_counted in the base's
# sort.o line of verify.sh (the patch's one hunk), then checks that the rename is present.
# The other half of finding 5, probes-dc/deeppatch.py (the choose_depths() block matched inside that function only),
# was fixed by lane R9 in this tree (R9-verify-review checked it); proofs_r10.sh runs deep.sh to show it works.
#   sh probes-r10/r7review_tree.sh DIR
set -eu
D=$1
W=$(cd "$(dirname "$0")/../../../.." && pwd -P)
rm -rf "$D"; mkdir -p "$D"
git -C "$W" archive HEAD research/native59 src tests/independence | tar -x -C "$D"
git -C "$W" archive claude/p4j-r7-review research/native59/phase4j/verify-r7-review | tar -x -C "$D"
git -C "$W" archive claude/p4j-r9-review research/native59/phase4j/verify-r9-review | tar -x -C "$D"
f=$D/research/native59/phase4j/verify-r7-review/verify.sh
sed -i '' 's/-Db4_forward_col=base_b4_forward_col /-Db4_forward_col=base_b4_forward_col -Db4_forward_col_counted=base_b4_forward_col_counted /' "$f"
grep -q 'b4_forward_col_counted=base_b4_forward_col_counted' "$f" || { echo "verify.sh fix NOT applied"; exit 1; }
echo "r7review tree ready: $D (verify-r7-review with the R8+ rename; verify-r9-review added)"
