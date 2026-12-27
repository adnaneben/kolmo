#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. The sort ledger (plan/ROUND10.md lane LS step 0 output): per input
# and block size, the sort's cycles per byte SORTED for phase4j (stage_lv.sh's whole-sort minimum, ns/B x GHZ; logs/
# ladder.log) and for codec 18 (build/indep-membench's "bwt" stage, MB/s of the LZP output, black box; logs/c18.log),
# plus codec 18's LZP share (bytes it sorts / input) and the ratio. GHZ (default 4.3) is this machine's cycles per ns
# under the profiler (stages-r9 rows: cycles / total ns 4.25-4.59, mean 4.30, files > 4 MB); the same factor converts
# both codecs' wall times, so their ratio does not depend on it.
#   ledger.py LADDER.log C18.log
import os, re, sys
ghz = float(os.environ.get('GHZ', '4.3'))
lad = {}
for l in open(sys.argv[1]):
    c = l.split()
    if len(c) >= 18 and c[2] == 'L0' and c[1] == 'stage_ls0' and c[0] != 'MEAN':
        lad[c[0]] = float(c[-1])
c18 = {}
for b in open(sys.argv[2]).read().split('file=')[1:]:
    h = b.split('\n')[0]
    name = os.path.basename(h.split()[0])
    n = int(re.search(r' n=(\d+)', h).group(1)); m = int(re.search(r'lzp=(\d+)', h).group(1))
    r = {k: float(v) for k, v in re.findall(r'  (\S+)\s+([\d.]+) MB/s', b)}
    c18[name] = (n, m, 1000 * ghz / r['bwt'])
print('| input | MiB | phase4j sort c/B (= per byte sorted; base, A/A-checked ladder) | c18 sorts | c18 sort c/B per byte sorted | c18 sort c/B per input byte | phase4j / c18 per byte sorted |')
print('|---|---:|---:|---:|---:|---:|---:|')
for name, (n, m, cs) in c18.items():
    key = next((k for k in lad if k == name[:14]), None)   # stage_lv.sh prints 14 characters
    p = lad[key] * ghz if key else None
    ps = '%.1f' % p if p else '-'
    rt = '%.2f' % (p / cs) if p else '-'
    print('| %s | %.2f | %s | %.1f%% | %.1f | %.1f | %s |' % (name, n / 1048576, ps, 100 * m / n, cs, cs * m / n, rt))
