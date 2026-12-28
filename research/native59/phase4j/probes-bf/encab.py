#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file, not Codex code. Development A/B of whole-CLI ENCODE cycles at one thread.
#   encab.py OUT.tsv ROUNDS POLICY[,POLICY..] PANEL.tsv name=BIN [name=BIN ...]
# For ROUNDS rounds, for every panel file and policy, runs every arm's `KW_POLICY=p KW_THREADS=1 BIN c FILE TMP` once
# under /usr/bin/time -l (arm order rotated per file and reversed on odd rounds), records instructions retired, cycles
# elapsed and peak memory footprint, and checks that every arm wrote the same frame (cmp). At the end, per policy and
# arm: the sum over files of the per-file MEDIAN cycles (over rounds), cycles per input byte, change against the first
# arm, and the instructions. load1 is logged per row. List the same binary twice under two names for an A/A arm.
# Development proxy only (kernel per-process cycles), not timing.
import os, re, statistics, subprocess, sys, tempfile, collections, filecmp

def run(cmd, env):
    r = subprocess.run(['/usr/bin/time', '-l'] + cmd, env=env, capture_output=True, text=True)
    if r.returncode:
        sys.exit('FAILED %s: %s' % (cmd, r.stderr[-400:]))
    g = lambda p: int(re.search(p, r.stderr).group(1))
    return g(r'(\d+)\s+instructions retired'), g(r'(\d+)\s+cycles elapsed'), g(r'(\d+)\s+peak memory footprint')

def main():
    out, rounds, pols, panel = sys.argv[1], int(sys.argv[2]), sys.argv[3].split(','), sys.argv[4]
    arms = [a.split('=', 1) for a in sys.argv[5:]]
    files = [l.rstrip('\n').split('\t') for l in open(panel) if l.strip()]
    tmp = tempfile.mkdtemp(prefix='encab-', dir=os.environ.get('BF_TMP'))
    res = collections.defaultdict(list)
    size = {}
    with open(out, 'a') as f:
        for r in range(rounds):
            for fi, (fam, kind, nbytes, path) in enumerate(files):
                size[path] = int(nbytes)
                for p in pols:
                    k = (r + fi) % len(arms)
                    order = arms[k:] + arms[:k]
                    if r % 2: order = order[::-1]
                    ref = None
                    for name, b in order:
                        env = dict(os.environ, KW_POLICY=p, KW_THREADS='1')
                        o = os.path.join(tmp, name + '.kw')
                        load = os.getloadavg()[0]
                        ins, cyc, peak = run(['nice', '-n', '10', b, 'c', path, o], env)
                        res[(p, name, path)].append((cyc, ins, peak))
                        f.write('\t'.join(map(str, [r, p, name, os.path.basename(path), nbytes, ins, cyc, peak,
                                                    '%.2f' % load])) + '\n')
                        if ref is None: ref = o
                        elif not filecmp.cmp(ref, o, shallow=False):
                            sys.exit('DIFFERENT FRAME %s %s policy %s' % (name, path, p))
                    for name, _ in arms:
                        os.remove(os.path.join(tmp, name + '.kw'))
                f.flush()
            print('round %d done, load1 %.2f' % (r, os.getloadavg()[0]), flush=True)
    os.rmdir(tmp)
    tot = sum(size.values())
    for p in pols:
        base = None
        print('policy %s: arm, Mcycles (sum of per-file medians), c/B, vs first, Minstr' % p)
        for name, _ in arms:
            c = sum(statistics.median(x[0] for x in res[(p, name, path)]) for path in size)
            i = sum(statistics.median(x[1] for x in res[(p, name, path)]) for path in size)
            if base is None: base = c
            print('  %-14s %10.1f %8.3f %+7.2f%% %10.1f' % (name, c / 1e6, c / tot, 100 * (c / base - 1), i / 1e6))

main()
