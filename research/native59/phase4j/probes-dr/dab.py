#!/usr/bin/env python3
# CLAUDE 2026-12-25 (lane DR): decode-only alternated A/B of several CLI builds (development measurement).
# Frames are encoded once by the first arm (all arms produce identical frames, proven separately); then for ROUNDS
# rounds, for every file, every arm decodes the same frame at one thread under /usr/bin/time -l (arm order rotated per
# file and per round, reversed on odd rounds). Output: OUT.tsv rows (round, arm, preset, file, n, cycles, instr, load1)
# and a summary: per arm and preset, the sum over files of the per-file median cycles, against the first arm.
# Usage: dab.py OUT.tsv SCRATCH ROUNDS PRESETS(comma: 8,9,10) name=bin ... -- FILE ...
import os, re, statistics, subprocess, sys, collections

def timed(cmd, env):
    r = subprocess.run(['/usr/bin/time', '-l', 'nice', '-n', '10'] + cmd, stdout=subprocess.DEVNULL,
                       stderr=subprocess.PIPE, env=env)
    e = r.stderr.decode('utf-8', 'replace')
    g = lambda pat: int((re.search(pat, e) or [0, 0])[1])
    return r.returncode, g(r'(\d+)\s+cycles elapsed'), g(r'(\d+)\s+instructions retired')

def main():
    out, scr, rounds, presets = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4].split(',')
    rest = sys.argv[5:]
    k = rest.index('--')
    arms = [a.split('=', 1) for a in rest[:k]]
    files = rest[k + 1:]
    os.makedirs(scr, exist_ok=True)
    env = dict(os.environ, KW_THREADS='1')
    frames = {}
    for p in presets:
        for f in files:
            fr = os.path.join(scr, '%s.%s.p4j' % (os.path.basename(f), p))
            if not os.path.exists(fr):
                e2 = dict(env, KW_POLICY=p)
                rc = subprocess.run([arms[0][1], 'c', f, fr], env=e2).returncode
                if rc: sys.exit('encode failed %s %s' % (f, p))
            frames[(p, f)] = fr
    dec = os.path.join(scr, 'dec.out')
    res = collections.defaultdict(list)
    log = open(out, 'a')
    j = 0
    for r in range(rounds):
        for p in presets:
            for f in files:
                j += 1
                order = arms[j % len(arms):] + arms[:j % len(arms)]
                if r % 2: order = order[::-1]
                for name, b in order:
                    load = os.getloadavg()[0]
                    if os.path.exists(dec): os.unlink(dec)
                    rc, cyc, ins = timed([b, 'd', frames[(p, f)], dec], env)
                    if rc: sys.exit('decode failed %s %s %s' % (name, f, p))
                    if r == 0 and subprocess.run(['cmp', '-s', f, dec]).returncode:
                        sys.exit('decode not exact %s %s %s' % (name, f, p))
                    res[(name, p, f)].append((cyc, ins))
                    log.write('\t'.join(map(str, [r, name, p, os.path.basename(f), os.path.getsize(f), cyc, ins,
                                                  '%.2f' % load])) + '\n')
                log.flush()
        print('round %d done, load1 %.2f' % (r, os.getloadavg()[0]), flush=True)
    if os.path.exists(dec): os.unlink(dec)
    n = sum(os.path.getsize(f) for f in files)
    for p in presets:
        base = None
        for name, _ in arms:
            c = sum(statistics.median(x[0] for x in res[(name, p, f)]) for f in files)
            i = sum(statistics.median(x[1] for x in res[(name, p, f)]) for f in files)
            if base is None: base = (c, i)
            print('policy %s %-14s %8.2f c/B %8.1f i/B  cyc %+.2f%%  instr %+.3f%%' %
                  (p, name, c / n, i / n, 100 * (c / base[0] - 1), 100 * (i / base[1] - 1)))
        # per file, first two arms and the others vs the first
        for f in files:
            m = [statistics.median(x[0] for x in res[(name, p, f)]) for name, _ in arms]
            print('   %-36s %9.1f Mc ' % (os.path.basename(f)[:36], m[0] / 1e6) +
                  ' '.join('%+6.2f%%' % (100 * (v / m[0] - 1)) for v in m[1:]))

main()
