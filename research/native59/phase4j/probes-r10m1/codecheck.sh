#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): new file, not Codex code (probes-r10/codecheck.sh for lane M1). Machine-code checks:
# fncmp (probes-r7/fncmp_np.py: every function, addresses normalised) of p4j-r10 -> p4j-r10m1 and p4j-r9 -> p4j-r10m1;
# text of the same-session rebuilt base p4j-r10m1-b0 (3bd81304 linked as p4j-r10m1) against p4j-r10; the A/A copy
# against p4j-r10m1; the Mach-O sections of p4j-r9, p4j-r10, p4j-r10m1-b0 and p4j-r10m1 (size -m: the thread-local
# sections must be gone). Every enc_*, dec_*, pjm_* and sort function must read "same". Logs in probes-r10m1/logs/.
#   sh probes-r10m1/codecheck.sh
set -u
H=$(cd "$(dirname "$0")/.." && pwd -P)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
L=$H/probes-r10m1/logs
export TMPDIR=/private/tmp/claude-501/s/022577916842/scratchpad/m1
mkdir -p "$TMPDIR" "$L"
{
  for pair in "p4j-r10 p4j-r10m1-b0" "p4j-r10m1 p4j-r10m1-aa" "p4j-r10 p4j-r10m1" "p4j-r9 p4j-r10m1"; do
    set -- $pair; sh "$H/probes-r6/textcmp.sh" "$B/$1" "$B/$2"
  done
  (cd "$B" && shasum -a 256 p4j-r9 p4j-r10 p4j-r10m1-b0 p4j-r10m1 p4j-r10m1-aa)
} > "$L/textcmp.log" 2>&1
python3 -I "$H/probes-r7/fncmp_np.py" "$B/p4j-r10" "$B/p4j-r10m1" > "$L/fncmp-r10-r10m1.txt" 2>&1
python3 -I "$H/probes-r7/fncmp_np.py" "$B/p4j-r9" "$B/p4j-r10m1" > "$L/fncmp-r9-r10m1.txt" 2>&1
python3 -I "$H/probes-r7/fncmp_np.py" "$B/p4j-r10" "$B/p4j-r10m1-b0" > "$L/fncmp-r10-b0.txt" 2>&1
for b in p4j-r9 p4j-r10 p4j-r10m1-b0 p4j-r10m1; do
  echo "== $b"; size -m "$B/$b"
  echo "   thread-local: $(otool -l "$B/$b" | grep -c -E 'sectname __thread') __thread_* sections, imports: $(nm -u "$B/$b" | grep -i tlv | tr '\n' ' ')"
done > "$L/sections.log" 2>&1
cat "$L/textcmp.log"
for f in r10-r10m1 r9-r10m1 r10-b0; do
  echo "== fncmp $f (not same):"; grep -v '^same ' "$L/fncmp-$f.txt"
  echo "   enc_/dec_/pjm_/sort functions not same: $(grep -v '^same ' "$L/fncmp-$f.txt" | grep -c -E ' (enc_|dec_|pjm_|sort|b4_sa|b4_forward|sa_)')"
  echo "   enc_/dec_/pjm_ functions compared and same: $(grep -c -E '^same (enc_|dec_|pjm_)' "$L/fncmp-$f.txt")"
done
grep -E '^==|thread|__text' "$L/sections.log"
