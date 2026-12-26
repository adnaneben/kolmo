#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane IL): new file, not Codex code. Sort-only A/B/C.. in cycles and instructions (lane V's
# probes-v/cyc_ab.sh with any number of arms): an arm is VAB:base or VAB:new (probes-v/vab.c's `one` mode: one
# b4_forward_col() of the first min(size, SB_CAP) bytes in its own process, under /usr/bin/time -l). ROUNDS rounds, the
# arms in the given order on odd rounds and reversed on even ones, all files of a round per arm in turn; per file and arm
# the minimum "cycles elapsed" and "instructions retired" over the rounds; then per arm the sum over the files in c/B
# and i/B of the summed bytes, and the change against the first arm. Load is printed per round. Development hints only.
#   cyc_ab.sh T ROUNDS "VAB1:base VAB1:new VAB2:new ..." FILE...      (SB_CAP default 32 MiB)
set -u
T=$1; R=$2; ARMS=($3); shift 3
cap=${SB_CAP:-33554432}
export SB_CAP=$cap
out=$(mktemp -d)
for r in $(seq 1 "$R"); do
  arms=("${ARMS[@]}")
  if [ $((r % 2)) -eq 0 ]; then rev=(); for ((i=${#arms[@]}-1;i>=0;i--)); do rev+=("${arms[i]}"); done; arms=("${rev[@]}"); fi
  echo "# round $r load $(uptime | sed 's/.*load averages*: //')"
  for a in "${arms[@]}"; do
    bin=${a%:*}; which=${a##*:}
    for f in "$@"; do
      { /usr/bin/time -l nice -n 10 "$bin" one "$which" "$T" "$f" >/dev/null; } 2> "$out/t"
      c=$(awk '/cycles elapsed/{print $1}' "$out/t"); i=$(awk '/instructions retired/{print $1}' "$out/t")
      echo "$a $(basename "$f") $c $i" >> "$out/rows"
    done
  done
done
for f in "$@"; do n=$(stat -f %z "$f"); [ "$n" -gt "$cap" ] && n=$cap; echo "$(basename "$f") $n"; done > "$out/sizes"
python3 -I - "$out/rows" "$out/sizes" "${ARMS[@]}" <<'EOF'
import sys, collections
rows, sizes, arms = sys.argv[1], sys.argv[2], sys.argv[3:]
n = dict((l.split()[0], int(l.split()[1])) for l in open(sizes))
c = collections.defaultdict(lambda: [1e30, 1e30])
for l in open(rows):
    a, f, cy, ins = l.split()
    b = c[(a, f)]; b[0] = min(b[0], int(cy)); b[1] = min(b[1], int(ins))
files = list(n)
lab = [a.split("/")[-1] for a in arms]
print("%-24s" % "file" + "".join(" %20s" % x[-20:] for x in lab))
for f in files:
    print("%-24s" % f[:24] + "".join(" %9.2f c %7.1f i" % (c[(a, f)][0] / n[f], c[(a, f)][1] / n[f]) for a in arms))
N = sum(n.values())
tot = [(sum(c[(a, f)][0] for f in files), sum(c[(a, f)][1] for f in files)) for a in arms]
print("%-24s" % "SUM c/B, i/B" + "".join(" %9.2f c %7.1f i" % (t[0] / N, t[1] / N) for t in tot))
print("%-24s" % "vs first arm" + "".join(" %+8.2f%% c %+6.2f%% i" % ((t[0] / tot[0][0] - 1) * 100, (t[1] / tot[0][1] - 1) * 100) for t in tot))
EOF
rm -rf "$out"
