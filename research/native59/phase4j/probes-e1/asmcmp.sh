#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Compares the assembly of one translation unit built from two
# source directories (bench flags), function by function, local labels and comments normalised: prints the functions
# whose code differs. Used to show that the one-thread paths (reduce_step(), the sorter without a team) compile to
# the same code as the base.
#   sh probes-e1/asmcmp.sh OLDDIR NEWDIR FILE.c OUTDIR
set -eu
here=$(cd "$(dirname "$0")/.." && pwd -P); root=$(cd "$here/../../.." && pwd -P)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
F="-O3 -mcpu=native -ffp-contract=off -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I$W -I$root/src"
mkdir -p "$4"
# shellcheck disable=SC2086
cc $F -I"$1" -I"$1/model" -S "$1/$3" -o "$4/old.s"
# shellcheck disable=SC2086
cc $F -I"$2" -I"$2/model" -S "$2/$3" -o "$4/new.s"
python3 -I - "$4/old.s" "$4/new.s" <<'EOF'
import sys, re
def funcs(p):
    f = {}; cur = None
    for l in open(p):
        m = re.match(r'^(_[A-Za-z0-9_.]+):', l)
        if m: cur = m.group(1); f[cur] = []; continue
        if cur is None or l.startswith('Lfunc_end'): continue
        l = re.sub(r'\s*;.*', '', l)
        if l.strip().startswith(('.loh', '.cfi', '.p2align')): continue
        l = re.sub(r'\b[Ll](CPI|tmp|BB|_)?[A-Za-z0-9_$.]*\d[A-Za-z0-9_$.]*', 'L', l)
        f[cur].append(l)
    return f
a, b = funcs(sys.argv[1]), funcs(sys.argv[2])
for k in sorted(set(a) | set(b)):
    if a.get(k) != b.get(k): print("differs: %s (%d -> %d lines)" % (k, len(a.get(k, [])), len(b.get(k, []))))
print("same: %d of %d functions of the old file" % (sum(1 for k in a if a.get(k) == b.get(k)), len(a)))
EOF
