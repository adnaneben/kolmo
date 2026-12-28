#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4): new file, not Codex code; a copy of lane R3's r3_tables.py with round 4's codec names,
# stacking for lite, mix and fast (p4j-r3, +N, +N+P, +N+P+M, +N+P+M+Q = p4j-r4), and a verdict column in which a
# cycle difference below 0.6% of the panel total is a tie (the verifier's A/A spread); bytes are exact, so any byte
# difference counts.
"""r4_tables.py ROWS[,ROWS...] [all|tables|stack|verdict|wins|perfile]: the tables of lanes/R4.md from bench.py rows
(later files win for the same codec+file). Run in the bench folder with rows-p4j-r4.tsv,rows-rivals-r5.tsv.
Development rows (cycles from /usr/bin/time -l), not timing."""
import sys, collections
B = '/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench'
quick = [l.split('\t')[3].strip() for l in open(B + '/panel-quick.tsv') if l.strip() and not l.startswith('#')]
rest = [l.split('\t')[3].strip() for l in open(B + '/panel-rest.tsv') if l.strip() and not l.startswith('#')]
R = collections.defaultdict(dict)
for f in sys.argv[1].split(','):
    lines = open(f).read().split('\n')
    hdr = lines[0].split('\t')
    for l in lines[1:]:
        if not l.strip(): continue
        r = dict(zip(hdr, l.split('\t')))
        R[r['codec']][r['file']] = r
PRESETS = ['p4j-r4-runs', 'p4j-r4-lite', 'p4j-r4-mix', 'p4j-r4-fast', 'p4j-r4-strong', 'p4j-r4-auto']
RIVALS = ['c18', 'bsc', 'bsc-e2', 'bsc-b128e2', 'bzip3', 'bzip3-b128']
OLD = ['p4j-r3-lite', 'p4j-r3-mix', 'p4j-r3-fast']
TIE = 0.006
STACK = [(p, [f'p4j-r3-{p}', f'p4j-r4n-{p}', f'p4j-r4np-{p}', f'p4j-r4npm-{p}', f'p4j-r4-{p}']) for p in ('lite', 'mix', 'fast')]
SETS = [('all 30', quick + rest), ('18 small (panel-quick)', quick), ('12 larger (panel-rest)', rest)]
MiB = 2 ** 20

def agg(c, files):
    rs = [R[c][f] for f in files if f in R[c]]
    if len(rs) != len(files) or any(r['rt'] != 'ok' for r in rs): return None
    i = sum(int(r['in']) for r in rs)
    g = lambda k: sum(int(r[k]) for r in rs)
    return dict(out=g('out'), ec=g('e_cyc') / i, dc=g('d_cyc') / i, ei=g('e_instr') / i, di=g('d_instr') / i,
                em=max(int(r['e_mem']) for r in rs) / MiB, dm=max(int(r['d_mem']) for r in rs) / MiB, n=i)

def table(codecs, title):
    print(f'\n### {title}\n')
    for label, files in SETS:
        print(f'**{label}** ({sum(int(R["c18"][f]["in"]) for f in files if f in R["c18"]):,} input bytes)\n')
        print('| codec | out bytes | enc cyc/B | dec cyc/B | enc instr/B | dec instr/B | enc peak MiB (max) | dec peak MiB (max) |')
        print('|---|---:|---:|---:|---:|---:|---:|---:|')
        for c in codecs:
            a = agg(c, files)
            if not a: print(f'| {c} | missing | | | | | | |'); continue
            print(f'| {c} | {a["out"]:,} | {a["ec"]:.1f} | {a["dc"]:.1f} | {a["ei"]:.0f} | {a["di"]:.0f} | {a["em"]:.1f} | {a["dm"]:.1f} |')
        print()

def wins(presets, rivals):
    print('\n### Per file: on how many files the preset is better than the rival\n')
    print('Columns: smaller output / fewer encode cycles / fewer decode cycles / all three / all three and peak memory '
          '(encode and decode) at most the rival\'s. Counts out of 30 (18 small | 12 larger).\n')
    print('| preset | rival | smaller | enc cycles | dec cycles | all three | all three + memory |')
    print('|---|---|---:|---:|---:|---:|---:|')
    for p in presets:
        for rv in rivals:
            cnt = []
            for files in (quick, rest):
                c = [0] * 5
                for f in files:
                    a, b = R[p].get(f), R[rv].get(f)
                    if not a or not b: continue
                    s = int(a['out']) < int(b['out']); e = int(a['e_cyc']) < int(b['e_cyc']); d = int(a['d_cyc']) < int(b['d_cyc'])
                    m = int(a['e_mem']) <= int(b['e_mem']) and int(a['d_mem']) <= int(b['d_mem'])
                    for k, v in enumerate((s, e, d, s and e and d, s and e and d and m)): c[k] += v
                cnt.append(c)
            print(f'| {p} | {rv} | ' + ' | '.join(f'{cnt[0][k] + cnt[1][k]} ({cnt[0][k]}\\|{cnt[1][k]})' for k in range(5)) + ' |')

def verdict(presets, rivals, label, files):
    print(f'\n### Totals against each rival ({label}): size, encode cycles, decode cycles\n')
    print('| preset | rival | bytes vs rival | enc cycles vs rival | dec cycles vs rival | all three better? | size/enc/dec with 0.6% ties | max peak enc/dec MiB (preset vs rival) | and memory? |')
    print('|---|---|---:|---:|---:|---|---|---|---|')
    for p in presets:
        a = agg(p, files)
        for rv in rivals:
            b = agg(rv, files)
            if not a or not b: continue
            s, e, d = a['out'] / b['out'] - 1, a['ec'] / b['ec'] - 1, a['dc'] / b['dc'] - 1
            ok = 'YES' if s < 0 and e < 0 and d < 0 else 'no (' + ', '.join(x for x, v in (('size', s), ('enc', e), ('dec', d)) if v >= 0) + ')'
            # lane R4: cycles within TIE of the rival are a tie; bytes are exact
            st = lambda v: 'win' if v <= -TIE else 'tie' if v < TIE else 'LOSS'
            tv = ('win' if s < 0 else 'LOSS') + '/' + st(e) + '/' + st(d)
            mm = 'yes' if s < 0 and e < 0 and d < 0 and a['em'] <= b['em'] and a['dm'] <= b['dm'] else 'no'
            print(f'| {p} | {rv} | {100*s:+.2f}% | {100*e:+.1f}% | {100*d:+.1f}% | {ok} | {tv} | {a["em"]:.0f}/{a["dm"]:.0f} vs {b["em"]:.0f}/{b["dm"]:.0f} | {mm} |')

def stack():
    for name, cs in STACK:
        table(cs, f'Stacking, preset {name}: p4j-r3, +N (sort), +N+P (frame), +N+P+M (inverse), +N+P+M+Q (model) = p4j-r4')

def perfile():
    print('\n### Per file: codec 18 against p4j-r4 mix and fast (bytes; cycles per input byte; decoder peak MiB)\n')
    print('| set | file | in bytes | c18 out | mix out | fast out | c18 enc | mix enc | fast enc | c18 dec | mix dec | fast dec | c18 dec MiB | mix dec MiB | fast dec MiB |')
    print('|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|')
    for label, files in (('small', quick), ('larger', rest)):
        for f in files:
            c, m, s = R['c18'][f], R['p4j-r4-mix'][f], R['p4j-r4-fast'][f]
            n = int(c['in'])
            cy = lambda r, k: f'{int(r[k]) / n:.0f}'
            mb = lambda r: f'{int(r["d_mem"]) / MiB:.1f}'
            print(f'| {label} | {f.split("/")[-1][:34]} | {n:,} | {int(c["out"]):,} | {int(m["out"]):,} | {int(s["out"]):,} | '
                  f'{cy(c, "e_cyc")} | {cy(m, "e_cyc")} | {cy(s, "e_cyc")} | {cy(c, "d_cyc")} | {cy(m, "d_cyc")} | {cy(s, "d_cyc")} | '
                  f'{mb(c)} | {mb(m)} | {mb(s)} |')

what = sys.argv[2] if len(sys.argv) > 2 else 'all'
if what == 'perfile': perfile()
if what in ('all', 'tables'):
    table(PRESETS, 'p4j-r4 presets'); table(RIVALS + OLD, 'Rivals and p4j-r3 (same session)')
    table(['p4j-r4-mix', 'p4j-r4-mix-aa', 'c18', 'c18-aa'], 'A/A: p4j-r4 mix and codec 18 measured twice in the same session')
if what in ('all', 'stack'): stack()
if what in ('all', 'verdict'):
    for label, files in SETS: verdict(PRESETS, RIVALS + OLD, label, files)
if what in ('all', 'wins'): wins(PRESETS, RIVALS)
