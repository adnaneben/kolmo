#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane EN): new file, not Codex code. Stage tables of several sorter builds (probes-en/build.sh:
# stage_en0, stage_ennt, stage_ennl, stage_en, or any stage_v-style binary), alternated: ROUNDS rounds, the arms in
# the given order on odd rounds and reversed on even ones, each arm `BIN REPS FILE...` (min over REPS per stage). For
# every file and arm it prints the minimum over the rounds of: L0 ind_L, L0 ind_S, L0 compact, L0 naming, L0 sum and
# the whole sort ("all" row sum), in ns per input byte, and the load average before each round.
#   stage_ab.sh ROUNDS REPS "BIN1 BIN2 ..." FILE...      (SB_CAP as stage_v: default 32 MiB prefixes)
# Development hints only, not timing.
set -u
R=$1; REPS=$2; ARMS=($3); shift 3
out=$(mktemp -d)
for r in $(seq 1 "$R"); do
  arms=("${ARMS[@]}")
  if [ $((r % 2)) -eq 0 ]; then rev=(); for ((i=${#arms[@]}-1;i>=0;i--)); do rev+=("${arms[i]}"); done; arms=("${rev[@]}"); fi
  echo "# round $r load $(uptime | sed 's/.*load averages*: //')"
  for a in "${arms[@]}"; do
    nice -n 10 "$a" "$REPS" "$@" | awk -v arm="$(basename "$a")" '
      / n=/ {f=$1}
      $1=="L0" {printf "%s %s L0 %s %s %s %s %s\n", arm, f, $5, $6, $7, $9, $17}
      $1=="all" {printf "%s %s ALL %s\n", arm, f, $17}' >> "$out/rows"
  done
done
python3 -I - "$out/rows" <<'EOF'
import sys, collections
best = collections.defaultdict(lambda: [1e9] * 6)
arms, files = [], []
for l in open(sys.argv[1]):
    c = l.split()
    arm, f = c[0], c[1]
    if arm not in arms: arms.append(arm)
    if f not in files: files.append(f)
    b = best[(arm, f)]
    if c[2] == "L0":
        for k in range(5): b[k] = min(b[k], float(c[3 + k]))
    else:
        b[5] = min(b[5], float(c[3]))
print("%-22s %-12s %7s %7s %7s %7s %7s %7s" % ("file", "arm", "indL", "indS", "compact", "naming", "L0", "sort"))
tot = collections.defaultdict(lambda: [0.0] * 6)
for f in files:
    for a in arms:
        b = best[(a, f)]
        print("%-22s %-12s %7.2f %7.2f %7.2f %7.2f %7.2f %7.2f" % (f[:22], a, *b))
        for k in range(6): tot[a][k] += b[k] / len(files)
for a in arms:
    print("%-22s %-12s %7.2f %7.2f %7.2f %7.2f %7.2f %7.2f" % ("MEAN", a, *tot[a]))
EOF
rm -rf "$out"
