#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# dccyc.py: alternated pjlcyc runs (model decoder alone: column decode and links decode) of several builds, A/A arm.
#
# WHAT: lane D2's cycab.py for probes-dc/pjlcyc: for ROUNDS rounds, runs every ARM (name=binary) once over FILES with
#       `pjlcyc -p PRESET -r REPS -m MODES`, in an order that rotates each round (round r starts at arm r mod k; odd
#       rounds reversed), appends every output row to OUT.tsv (round, arm, load1, then pjlcyc's columns). At the end
#       prints, per arm and mode, the median over rounds of the TOTAL cycles/B and instructions/B, and the change
#       against the first arm; then the same per file for the first mode letter given in -f (optional).
#       An A/A arm is the same binary under a second name. Development proxy only (kernel counters), not timing.
# WHO:  Claude, 2026-12-26, lane DC (round 8). New file.
#
# Usage: dccyc.py OUT.tsv PRESET ROUNDS REPS MODES name=bin [name=bin ...] -- FILE...
import os, statistics, subprocess, sys, time

def main():
    out, preset, rounds, reps, modes = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4], sys.argv[5]
    rest = sys.argv[6:]
    k = rest.index('--')
    arms = [a.split('=', 1) for a in rest[:k]]
    files = rest[k + 1:]
    tot = {n: [] for n, _ in arms}      # per run: {mode: (c, i)}
    per = {n: {} for n, _ in arms}      # file -> mode -> [c...]
    with open(out, 'a') as f:
        for r in range(rounds):
            order = arms[r % len(arms):] + arms[:r % len(arms)]
            if r % 2:
                order = order[::-1]
            for name, b in order:
                load = os.getloadavg()[0]
                t0 = time.time()
                p = subprocess.run(['nice', '-n', '10', b, '-p', preset, '-r', reps, '-m', modes] + files,
                                   capture_output=True, text=True)
                if p.returncode != 0:
                    print('FAILED', name, p.returncode, p.stdout, p.stderr, file=sys.stderr)
                    sys.exit(3)
                for line in p.stdout.splitlines():
                    c = line.split('\t')
                    f.write('\t'.join([str(r), name, '%.2f' % load] + c) + '\n')
                    vals = {}
                    for j in range(3, len(c) - 2, 3):
                        m = c[j]
                        key = m
                        q = 2
                        while key in vals:
                            key = m + str(q); q += 1
                        vals[key] = (float(c[j + 1]), float(c[j + 2]))
                    if c[0] == 'TOTAL':
                        tot[name].append(vals)
                    else:
                        for key, v in vals.items():
                            per[name].setdefault(c[0], {}).setdefault(key, []).append(v[0])
                f.flush()
                print('round %d %-10s load1 %.2f  %s  (%.0f s)' % (r, name, load, '  '.join(
                    '%s %.2f' % (m, v[0]) for m, v in tot[name][-1].items()), time.time() - t0), flush=True)
    keys = list(tot[arms[0][0]][0].keys())
    print('arm\t' + '\t'.join('%s_c/B\t%s_i/B\t%s_vs_first' % (m, m, m) for m in keys) + '\tlinks/col')
    base = {}
    for name, _ in arms:
        row = [name]
        med = {}
        for m in keys:
            c = statistics.median(x[m][0] for x in tot[name])
            i = statistics.median(x[m][1] for x in tot[name])
            med[m] = c
            if m not in base:
                base[m] = c
            row += ['%.2f' % c, '%.1f' % i, '%+.2f%%' % (100 * (c / base[m] - 1))]
        if 't' in med and 'p' in med:
            row.append('%+.2f%%' % (100 * (med['p'] / med['t'] - 1)))
        print('\t'.join(row))
    print('per file (median over rounds, c/B; change against the first arm), mode by mode')
    first = arms[0][0]
    for fn in per[first]:
        for m in keys:
            if m not in per[first][fn]:
                continue
            b0 = statistics.median(per[first][fn][m])
            cells = []
            for name, _ in arms[1:]:
                v = statistics.median(per[name][fn][m])
                cells.append('%s %+.2f%%' % (name, 100 * (v / b0 - 1)))
            print('%s\t%s\t%.2f\t%s' % (fn, m, b0, '\t'.join(cells)))

main()
