#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# cycab.py: alternated pjcyc runs (model stage alone) of several builds, with an A/A arm.
#
# WHAT: for ROUNDS rounds, runs every ARM (name=binary) once over FILES with `pjcyc -p PRESET -r REPS`, in an order
#       that rotates each round (round r starts at arm r mod k; odd rounds reversed), and records each run's TOTAL
#       line (and the per-file rows) in OUT.tsv. An A/A arm is simply the same binary listed twice under two names.
#       At the end prints, per arm, the median over rounds of the decode and encode cycles per byte and the decode
#       and encode instructions per byte, and each arm's change against the first arm. load1 is logged per run.
#       Development proxy only (kernel per-process cycle and instruction counters, pjcyc.c), not timing.
# WHO:  Claude, 2026-12-24, lane D2 (round 6). New file.
#
# Usage: cycab.py OUT.tsv PRESET ROUNDS REPS name=bin [name=bin ...] -- FILE...
import os, statistics, subprocess, sys, time

def main():
    out, preset, rounds, reps = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
    rest = sys.argv[5:]
    k = rest.index('--')
    arms = [a.split('=', 1) for a in rest[:k]]
    files = rest[k + 1:]
    res = {n: [] for n, _ in arms}
    with open(out, 'a') as f:
        for r in range(rounds):
            order = arms[r % len(arms):] + arms[:r % len(arms)]
            if r % 2:
                order = order[::-1]
            for name, b in order:
                load = os.getloadavg()[0]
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
                        # TOTAL n z enc_c enc_i dec_c dec_i enc_MB dec_MB
                        res[name].append((float(c[3]), float(c[4]), float(c[5]), float(c[6])))
                f.flush()
                print('round %d %-12s load1 %.2f  dec %.2f c/B  enc %.2f c/B  (%.0f s)' %
                      (r, name, load, res[name][-1][2], res[name][-1][0], time.time() - t0), flush=True)
    base = None
    print('arm\tdec_c/B\tenc_c/B\tdec_i/B\tenc_i/B\tdec_vs_first\tenc_vs_first\tdec_runs')
    for name, _ in arms:
        v = res[name]
        dc = statistics.median(x[2] for x in v)
        ec = statistics.median(x[0] for x in v)
        di = statistics.median(x[3] for x in v)
        ei = statistics.median(x[1] for x in v)
        if base is None:
            base = (dc, ec)
        print('%s\t%.2f\t%.2f\t%.1f\t%.1f\t%+.2f%%\t%+.2f%%\t%s' %
              (name, dc, ec, di, ei, 100 * (dc / base[0] - 1), 100 * (ec / base[1] - 1),
               ' '.join('%.2f' % x[2] for x in v)))

main()
