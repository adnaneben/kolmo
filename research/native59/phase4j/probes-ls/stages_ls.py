#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): copy of lane TF's probes-tf/stages.py (claude/p4j-tf) with one addition: the LS_BLK probe's
# stderr lines (lsframe.py: one per sorted block: input length n, sorted length m, copied, lag, counted, the sort's ns)
# are kept in a last column "blocks" as n:m:copied:lag:counted:ns separated by ';' (empty for a build without LS_BLK,
# e.g. TF's p4j-r7c profiler build). TF's header follows.
# CLAUDE 2026-12-26 (lane TF): new file, not Codex code. The panel's encoder stage table (lane TF deliverable 1,
# plan/ROUND8.md "Lane TF"): runs a -DP4J_PROF build (prof.h, lane L) at one thread on every panel file for each
# policy, REPS times (files in panel order, policies alternated inside a file), and writes one TSV row per run:
# policy, file, bytes, cycles and instructions (/usr/bin/time -l), ru_minflt ("page reclaims"), ru_maxrss, footprint,
# the profiler's total ns and, per stage, ns and minor faults. Stage cycles = stage ns x cycles / total ns (lane L's
# profrun.py method). Not timing evidence (development rows; load is recorded per run).
#   stages_ls.py BIN PANEL.tsv OUT.tsv REPS POLICY...
import os, re, subprocess, sys, tempfile, time
bin_, panel, outp, reps = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
pols = sys.argv[5:]
NAMES = ["shell", "frame", "trial", "sort", "model", "trialrun", "prefilter", "copytrial", "crc", "move", "alloc", "lane",
         "krans", "autocount", "exacttrial", "trialsort", "expand"]
files = []
for line in open(panel):
    f = line.rstrip('\n').split('\t')
    if len(f) >= 4 and f[2].isdigit():
        files.append((f[0], int(f[2]), f[3]))
tmp = tempfile.mkdtemp(prefix='lsst', dir=os.environ.get('LS_SCRATCH', None))
new = not os.path.exists(outp) or os.path.getsize(outp) == 0
out = open(outp, 'a')
if new:
    out.write('\t'.join(['rep', 'policy', 'file', 'bytes', 'cyc', 'ins', 'minflt', 'maxrss', 'foot', 'total_ns', 'load1'] +
                        [s + '_ns' for s in NAMES] + [s + '_flt' for s in NAMES] + ['blocks']) + '\n')
for rep in range(reps):
    for fam, n, path in files:
        order = pols if rep % 2 == 0 else pols[::-1]
        for pol in order:
            # wait (not stop) while ok.sh refuses: another lane's final session, a quiet request or an official timing
            while subprocess.run([os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ok.sh')],
                                 capture_output=True).returncode:
                time.sleep(20)
            env = dict(os.environ, KW_POLICY=pol, KW_THREADS='1')
            o = os.path.join(tmp, 'o')
            r = subprocess.run(['nice', '-n', '10', '/usr/bin/time', '-l', bin_, 'c', path, o], env=env,
                               capture_output=True, text=True)
            e = r.stderr

            def g(pat):
                m = re.search(pat, e)
                return int(m.group(1)) if m else 0
            st = {m.group(1): (int(m.group(2)), int(m.group(3))) for m in re.finditer(r'^PROF (\S+) (\d+) (\d+)$', e, re.M)}
            blk = ';'.join(':'.join(m.groups()) for m in re.finditer(
                r'^LSBLK n (\d+) m (\d+) copied (\d+) lag (\d+) counted (\d+) inner \d+ ns (\d+)$', e, re.M))
            row = [rep, pol, os.path.basename(path), n, g(r'(\d+)\s+cycles elapsed'), g(r'(\d+)\s+instructions retired'),
                   g(r'(\d+)\s+page reclaims'), g(r'(\d+)\s+maximum resident set size'), g(r'(\d+)\s+peak memory footprint'),
                   g(r'PROF total_ns (\d+)'), '%.2f' % os.getloadavg()[0]]
            row += [st.get(s, (0, 0))[0] for s in NAMES] + [st.get(s, (0, 0))[1] for s in NAMES] + [blk]
            out.write('\t'.join(map(str, row)) + '\n')
            out.flush()
            if r.returncode:
                print('FAIL', pol, path, e[-500:], file=sys.stderr)
            if os.path.exists(o):
                os.unlink(o)
os.rmdir(tmp)
