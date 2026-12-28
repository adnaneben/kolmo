#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Which functions a one-thread ENCODE executes, per panel file
# and policy: the command line of this tree built with clang's source-based coverage (-fprofile-instr-generate
# -fcoverage-mapping; same flags as mkcand.sh otherwise), one encode per file and policy (KW_THREADS=1), and
# llvm-profdata's per-function counts; the functions with a count above zero go to OUT/funcs-FILE-pPOL.txt.
# textpages.py maps these sets onto the layout of each stage binary (the 16 KiB text pages they cover).
#   sh encfuncs.sh OUTDIR [POLICIES]
set -u
here=$(cd "$(dirname "$0")/.." && pwd -P)
O=$1; POLS=${2:-7 8 9 10 11 12}
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
mkdir -p "$O"
sh "$here/probes-r7c/mkcand.sh" "$here" "$O/p4j-cov" "-fprofile-instr-generate -fcoverage-mapping" || exit 1
grep -hv '^#' "$B/panel-quick.tsv" "$B/panel-rest.tsv" | cut -f4 | while read -r f; do
  n=$(basename "$f")
  for p in $POLS; do
    LLVM_PROFILE_FILE="$O/x.profraw" KW_THREADS=1 KW_POLICY=$p "$O/p4j-cov" c "$f" "$O/x.z" || echo "FAIL $n $p"
    xcrun llvm-profdata merge -o "$O/x.profdata" "$O/x.profraw"
    xcrun llvm-profdata show --all-functions --counts "$O/x.profdata" | awk '
      /^  [^ ].*:$/ { name=$1; sub(/:$/,"",name); next }
      /Function count:/ { if ($3+0 > 0) { sub(/^.*:/,"",name); print name } }' | sort -u > "$O/funcs-$n-p$p.txt"
  done
done
rm -f "$O/x.profraw" "$O/x.profdata" "$O/x.z"
echo "encfuncs done: $(ls "$O"/funcs-*.txt | wc -l) sets"
