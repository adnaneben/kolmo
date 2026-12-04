#!/usr/bin/env python3
"""Queued timing of the columnar route (codec 57): main vs main again (A/A) vs the columnar build, encode and decode
separately, -T1/-T4/-T10 encode, -T1/-T10 decode, wall, CPU and peak RSS from /usr/bin/time -l, 3 rounds with the
arm order rotated and the cells shuffled; a cell waits for load1 < 12 and is redone once if the load ends >= 12. Every
decode is checked by SHA-256. Rows (JSON lines) are appended to the rows file; a finished cell is skipped on resume.
usage: timing.py <V> <rows.jsonl>     (binaries: <V>/formats/columnar/bin/kolmo-{main,col})"""
import hashlib, json, os, random, re, subprocess, sys, tempfile, time

V, OUT = sys.argv[1], sys.argv[2]
BIN = {'main': f'{V}/formats/columnar/bin/kolmo-main', 'main_aa': f'{V}/formats/columnar/bin/kolmo-main',
       'col': f'{V}/formats/columnar/bin/kolmo-col'}
C = f'{V}/formats/columnar/corpus'
FILES = ['dev/owid_energy.snappy.parquet', 'dev/ghcn_2024.snappy.parquet', 'dev/synth_orders.snappy_v2_nodict.parquet',
         'dev/owid_co2.none.parquet', 'dev/ghcn_2024.uncompressed.feather', 'holdout/backblaze.snappy.parquet',
         'holdout/synth_sensor.snappy.parquet', 'dev/gaia.zstd.parquet']
LEVELS = ['3', '5', '9']


def load1():
    return float(os.getloadavg()[0])


def timed(cmd, out):
    with open(out, 'wb') as f:
        r = subprocess.run(['/usr/bin/time', '-l'] + cmd, stdout=f, stderr=subprocess.PIPE, check=True)
    e = r.stderr.decode()
    m = re.search(r'([\d.]+) real\s+([\d.]+) user\s+([\d.]+) sys', e)
    rss = re.search(r'(\d+)\s+maximum resident set size', e)
    return float(m.group(1)), float(m.group(2)) + float(m.group(3)), int(rss.group(1)) if rss else -1


done = set()
if os.path.exists(OUT):
    for line in open(OUT):
        try: d = json.loads(line); done.add((d['round'], d['arm'], d['file'], d['level'], d['op'], d['T']))
        except Exception: pass
random.seed(57)
with tempfile.TemporaryDirectory() as td:
    for rnd in range(3):
        cells = [(f, lv) for f in FILES for lv in LEVELS]; random.shuffle(cells)
        arms = list(BIN); arms = arms[rnd % 3:] + arms[:rnd % 3]
        for f, lv in cells:
            src = f'{C}/{f}'; want = hashlib.sha256(open(src, 'rb').read()).hexdigest()
            for arm in arms:
                k = BIN[arm]; z = f'{td}/z'; d = f'{td}/d'; fresh = False
                for op, T in [('enc', 1), ('enc', 4), ('enc', 10), ('dec', 1), ('dec', 10)]:
                    if (rnd, arm, f, lv, op, T) in done: continue
                    for attempt in range(2):
                        while load1() >= 12: time.sleep(20)
                        if op == 'enc':
                            w, c, rss = timed([k, f'-{lv}', f'-T{T}', '-c', src], z if T == 1 else f'{td}/zt'); fresh = fresh or T == 1
                        else:
                            if not fresh: timed([k, f'-{lv}', '-T1', '-c', src], z); fresh = True
                            w, c, rss = timed([k, '-d', f'-T{T}', '-c', z], d)
                            if hashlib.sha256(open(d, 'rb').read()).hexdigest() != want: raise SystemExit(f'decode mismatch {arm} {f} {lv}')
                        if load1() < 12: break
                    row = dict(round=rnd, arm=arm, file=f, level=lv, op=op, T=T, wall=w, cpu=c, rss=rss,
                               size=os.path.getsize(z), load_end=load1())
                    with open(OUT, 'a') as o: o.write(json.dumps(row) + '\n')
