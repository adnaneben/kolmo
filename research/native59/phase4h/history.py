"""Recompute old observations using reports only. No historical codecs or inputs."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/history.py: refusing python -O; its checks are assert statements')
import csv
import json
from pathlib import Path
p = Path(__file__).resolve().parent.parent
g = p/'phase4g'
f = p/'phase4cdef'


def rows(path):
    with path.open() as rd:
        return list(csv.DictReader(rd, delimiter='\t' if path.suffix == '.tsv' else ','))


def history():
    old = rows(f/'paired/cells.tsv')
    h, m, c = [sum(int(r[k+'_bytes'] or 0) for r in old) for k in 'HMC']
    yes = [r for r in old if r['C_bytes']]
    assert len(yes) == 7 and h == 4010673 and m == 3969369
    assert sum(int(r['H_bytes']) for r in yes)-c == -17305
    worst = max(int(r['H_bytes'])-int(r['M_bytes']) for r in old)
    e = [r for r in rows(f/'matched/phases.csv')
         if r['input'] in ('13','17') and r['threads']=='1' and r['op']=='x4_dec' and r['control']=='M']
    dec = [[r['input'], round(float(r['wall_ms_ratio']),2), round(float(r['rss_B_ratio']),2)] for r in e]
    assert dec == [['13',20.47,3.48],['17',13.98,1.70]]
    pairs = sum(int(r['H_slower_both_count']) for r in rows(f/'s58/paired.csv')
                if r['input']=='40' and r['op']=='x4_dec')
    assert pairs == 15
    prev = rows(g/'h/panel.csv')
    totals = {a: sum(int(r['bytes']) for r in prev if r['arm']==a and r['threads']=='1')
              for a in ('main','H','A','compact','sparse','no_mix')}
    assert totals['H']-totals['main']==1579
    return dict(s59=dict(H=h,M=m,H_minus_M=h-m,C7=c,H7_minus_C7=-17305,
                decode_T1_elapsed_and_rss=dec,worst=worst,
                gap_without_worst=h-m-worst,need=h-(98*m//100)),
                s58_trailer_slower_both=pairs,phase4g=totals)


if __name__ == '__main__':
    print(json.dumps(history(), indent=2))
