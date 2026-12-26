#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane IL): new file, not Codex code. Stage tables of several sorter builds (probes-il/build.sh:
# stage_il0, stage_il0aa, stage_ilnt, stage_ilnl, stage_il, or any probes-v/stage_v.c binary), alternated as lane EN's
# probes-en/stage_ab.sh (ROUNDS rounds, the arms in the given order on odd rounds and reversed on even ones), but the
# summary is PER LEVEL: for every arm, file and stage the minimum over the rounds of the level-0 row, the level-1 row
# and the sum of the rows of levels 2 and deeper (each level's own minimum), then the six-file MEAN. Columns: classify
# (incl. the counts), lmsbits, seed, ind_L, ind_S, compact, naming, reduced, recount, mapback, fseed, find_L, find_S,
# the level's sum (with alloc and free), and the whole sort ("all" row). SB_THREADS as stage_v (default 1).
#   stage_lv.sh ROUNDS REPS "BIN1 BIN2 ..." FILE...      (SB_CAP as stage_v: default 32 MiB prefixes)
# Development hints only, not timing.
set -u
R=$1; REPS=$2; ARMS=($3); shift 3
out=$(mktemp -d)
for r in $(seq 1 "$R"); do
  arms=("${ARMS[@]}")
  if [ $((r % 2)) -eq 0 ]; then rev=(); for ((i=${#arms[@]}-1;i>=0;i--)); do rev+=("${arms[i]}"); done; arms=("${rev[@]}"); fi
  echo "# round $r load $(uptime | sed 's/.*load averages*: //')"
  for a in "${arms[@]}"; do
    nice -n 10 "$a" "$REPS" "$@" | awk -v arm="$(basename "$a")" -v rnd="$r" '
      / n=/ {f=$1}
      $1 ~ /^L[0-9]/ || $1=="all" {printf "%s %s %s %s", rnd, arm, f, $1; for(i=2;i<=NF;i++) printf " %s", $i; printf "\n"}' >> "$out/rows"
  done
done
cp "$out/rows" "${STAGE_ROWS:-/dev/null}" 2>/dev/null || true
python3 -I - "$out/rows" <<'EOF'
import sys, collections
# columns of stage_v.c's rows: classify lmsbits seed ind_L ind_S compact lengths naming reduced recount mapback fseed
# find_L find_S column sum
names = ["classify","lmsbits","seed","ind_L","ind_S","compact","lengths","naming","reduced","recount","mapback","fseed",
         "find_L","find_S","column","sum"]
show = [0,1,2,3,4,5,7,8,9,10,11,12,13,15]
best = {}   # (arm, file, levelname) -> list of mins
arms, files, levels = [], [], set()
for l in open(sys.argv[1]):
    c = l.split()
    rnd, arm, f, lv = c[0], c[1], c[2], c[3]
    v = [float(x) for x in c[4:]]
    if arm not in arms: arms.append(arm)
    if f not in files: files.append(f)
    levels.add(lv)
    k = (arm, f, lv)
    b = best.setdefault(k, [1e9] * len(v))
    for i in range(len(v)): b[i] = min(b[i], v[i])
def row(arm, f, which):
    if which in ("L0", "L1", "all"):
        return best.get((arm, f, which), [0.0] * 16)
    s = [0.0] * 16
    for lv in levels:
        if lv.startswith("L") and int(lv[1:]) >= 2 and (arm, f, lv) in best:
            b = best[(arm, f, lv)]
            for i in range(16): s[i] += b[i]
    return s
hdr = "%-14s %-12s %-4s" % ("file", "arm", "lvl") + "".join(" %7s" % names[i][:7] for i in show) + " %7s" % "sort"
print(hdr)
mean = collections.defaultdict(lambda: [0.0] * 17)
for f in files:
    for a in arms:
        al = best.get((a, f, "all"), [0.0] * 16)[15]
        for w in ("L0", "L1", "L2+", "L1+"):
            if w == "L1+":
                r1, r2 = row(a, f, "L1"), row(a, f, "L2+")
                r = [r1[i] + r2[i] for i in range(16)]
            else:
                r = row(a, f, w)
            print("%-14s %-12s %-4s" % (f[:14], a[:12], w) + "".join(" %7.2f" % r[i] for i in show) + " %7.2f" % al)
            m = mean[(a, w)]
            for i in range(16): m[i] += r[i] / len(files)
            m[16] += al / len(files)
for w in ("L0", "L1", "L2+", "L1+"):
    for a in arms:
        m = mean[(a, w)]
        print("%-14s %-12s %-4s" % ("MEAN", a[:12], w) + "".join(" %7.2f" % m[i] for i in show) + " %7.2f" % m[16])
EOF
rm -rf "$out"
