#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# elab.py: alternated elcyc runs (model ENCODER alone) of several builds, with an A/A arm.
#
# WHAT: probes-d2/cycab.py for the encoder: for ROUNDS rounds runs every ARM (name=binary) once over FILES with
#       `elcyc -p PRESET -r REPS`, the order rotating each round (round r starts at arm r mod k; odd rounds
#       reversed); every row goes to OUT.tsv with the round, arm, preset and load1. At the end, per arm: the median
#       over rounds of the encode cycles and instructions per byte, the change against the first arm, and every
#       round's value. An A/A arm is the same binary under a second name. Development proxy, not timing.
# WHO:  Claude, 2026-12-26, lane EL (round 8). New file (cycab.py's method).
#
# Usage: elab.py OUT.tsv PRESET ROUNDS REPS name=bin [name=bin ...] -- FILE...
import os, statistics, subprocess, sys, time

def main():
    out, preset, rounds, reps = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
    rest = sys.argv[5:]
    k = rest.index('--')
    arms = [a.split('=', 1) for a in rest[:k]]
    files = rest[k + 1:]
    res = {n: [] for n, _ in arms}
    loads = []
    with open(out, 'a') as f:
        for r in range(rounds):
            order = arms[r % len(arms):] + arms[:r % len(arms)]
            if r % 2:
                order = order[::-1]
            for name, b in order:
                load = os.getloadavg()[0]
                loads.append(load)
                t0 = time.time()
                p = subprocess.run(['nice', '-n', '10', b, '-p', preset, '-r', reps] + files, capture_output=True,
                                   text=True)
                if p.returncode != 0:
                    print('FAILED', name, p.returncode, p.stderr, file=sys.stderr)
                    sys.exit(3)
                for line in p.stdout.splitlines():
                    c = line.split('\t')
                    f.write('\t'.join([str(r), name, preset, '%.2f' % load] + c) + '\n')
                    if c[0] == 'TOTAL':
                        res[name].append((float(c[3]), float(c[4]), float(c[2])))
                f.flush()
                print('round %d %-14s load1 %.2f  enc %.3f c/B  %.3f i/B  (%.0f s)' %
                      (r, name, load, res[name][-1][0], res[name][-1][1], time.time() - t0), flush=True)
    base = None
    print('load1 %.2f..%.2f' % (min(loads), max(loads)))
    print('arm\tenc_c/B\tenc_i/B\tbytes\tenc_vs_first\tinstr_vs_first\trounds')
    for name, _ in arms:
        v = res[name]
        ec = statistics.median(x[0] for x in v)
        ei = statistics.median(x[1] for x in v)
        if base is None:
            base = (ec, ei)
        print('%s\t%.3f\t%.3f\t%.0f\t%+.2f%%\t%+.2f%%\t%s' %
              (name, ec, ei, v[-1][2], 100 * (ec / base[0] - 1), 100 * (ei / base[1] - 1),
               ' '.join('%.3f' % x[0] for x in v)))

main()
