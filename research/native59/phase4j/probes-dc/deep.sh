#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# deep.sh: lane DC's deep-tree differential. The encoder never shapes a tree deeper than LEAN_MAXD (21) on real data
# (the weight floor runs/4096 bounds the bisection), but a valid stream may describe one (depths up to MAX_DEPTH 24),
# and then fast's decoder leaves the lean walk for lane G's path. This forces that path: copy A of pjlpair is
# BASE_PJM (the base tree's pjm.c) with a test-only patch (deeppatch.py): under -DDC_DEEP choose_depths() gives the 25
# symbols of deepgen.py's strings a chain tree of depths 1..24, 24, and A's decoder prints "DEEP maxd=" once when it
# sees maxd > LEAN_MAXD. Copy B is this tree's pjm.c, unpatched. pjlpair then decodes A's streams with both copies in
# every preset and mode (column, plain links, compact links) and checks both columns against the input and A's link
# entries against B's.
# WHO: Claude, 2026-12-26, lane DC (round 8). New file, test only.
#   sh deep.sh BASE_PJM SCRATCH_DIR > LOG
set -eu
here=$(cd "$(dirname "$0")" && pwd)
base=$1; s=$2
mkdir -p "$s"
python3 -I "$here/deeppatch.py" "$base" "$s/pjm_base_deep.c"
python3 -I "$here/deepgen.py" "$s/deep"
FA="-DDC_DEEP" sh "$here/mkpair.sh" "$s/pr_deep" "$s/pjm_base_deep.c" "$here/../model/pjm.c"
for pr in fast lite mix strong; do
  for m in t p c; do
    echo "== $pr $m"
    "$s/pr_deep" $pr $m 1 "$s"/deep/*.b0 2>&1
  done
done
rm -rf "$s/deep"
