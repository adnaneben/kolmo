#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# prof12.py: one-thread stage ledger (prof.h, -DP4J_PROF) of a policy over a list of panel files (lane EL step 0 (iii)).
#
# WHAT: runs PROF_BIN (a CLI built with -DP4J_PROF, e.g. build.sh's p4j-l-prof recipe) with KW_POLICY=POLICY and
#       KW_THREADS=1 REPS times per file (`c IN OUT`), takes the median of each stage's ns over the repetitions, and
#       prints per file: total ms, then sort, model, trial (trial + trialsort + trialrun + exacttrial + copytrial),
#       prefilter, crc, alloc, shell+frame+rest in ms, and the model's share. FILES is files.tsv (family kind bytes
#       path) filtered to the names given. Wall-clock stage times (CLOCK_UPTIME_RAW): a development ledger, not timing.
# WHO:  Claude, 2026-12-26, lane EL (round 8). New file.
#
# Usage: prof12.py PROF_BIN POLICY REPS FILES_TSV SCRATCH NAME...
import os, statistics, subprocess, sys

def main():
    binp, pol, reps, ftsv, scratch = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4], sys.argv[5]
    want = sys.argv[6:]
    paths = {}
    for line in open(ftsv):
        c = line.rstrip('\n').split('\t')
        paths[os.path.basename(c[3])] = c[3]
    env = dict(os.environ, KW_POLICY=pol, KW_THREADS='1')
    groups = {'sort': ['sort'], 'model': ['model'],
              'trials': ['trial', 'trialsort', 'trialrun', 'exacttrial', 'copytrial'],
              'prefilter': ['prefilter'], 'crc': ['crc'], 'alloc': ['alloc']}
    print('file\ttotal_ms\t' + '\t'.join(groups) + '\trest\tmodel_share\tload1')
    tot = {}
    for nm in want:
        runs = []
        for r in range(reps):
            out = os.path.join(scratch, 'prof12.out')
            p = subprocess.run(['nice', '-n', '10', binp, 'c', paths[nm], out], env=env, capture_output=True, text=True)
            st = {}
            for line in p.stderr.splitlines():
                c = line.split()
                if c and c[0] == 'PROF' and c[1] != 'total_ns':
                    st[c[1]] = int(c[2])
            runs.append(st)
            os.unlink(out)
        keys = set(k for s in runs for k in s)
        med = {k: statistics.median(s.get(k, 0) for s in runs) for k in keys}
        total = sum(med.values())
        row = [sum(med.get(k, 0) for k in ks) for ks in groups.values()]
        rest = total - sum(row)
        for g, v in zip(list(groups) + ['rest', 'total'], row + [rest, total]):
            tot[g] = tot.get(g, 0) + v
        print('%s\t%.1f\t%s\t%.1f\t%.1f%%\t%.2f' % (nm, total / 1e6, '\t'.join('%.1f' % (v / 1e6) for v in row),
                                               rest / 1e6, 100 * med.get('model', 0) / total, os.getloadavg()[0]))
    print('SUM\t%.1f\t%s\t%.1f\t%.1f%%' % (tot['total'] / 1e6, '\t'.join('%.1f' % (tot[g] / 1e6) for g in groups),
                                          tot['rest'] / 1e6, 100 * tot['model'] / tot['total']))

main()
