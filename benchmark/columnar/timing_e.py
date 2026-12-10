#!/usr/bin/env python3
"""Columnar route (codec 57, PR #131) behind the rebuild switch e: effect map at -U, the switch off and on
(quiet window only; run through tools/timed.sh).

Arms: A = Kolmo main (MAIN binary) -U, A2 = main again (A/A), Boff = the lane build (NEW binary) -U without the
switch (must write main's bytes), Bon = the same build with -Ue.
Cells (cells file, one path per line, '#' comments): Snappy Parquet and uncompressed Arrow files the route takes,
and controls it must not slow down: a Parquet file the footer gate declines and a file that is not columnar at all
(Bon must write A's bytes on both).
Encode at -T1/-T4/-T10 and decode at -T1/-T4/-T10 as separate processes under /usr/bin/time -l (wall, user+sys, max
RSS) plus perf_counter wall. ROUNDS rounds (default 5); cells shuffled per round (seed 5700 + round), arm order
rotated per cell and round. Before every cell: wait while load1 >= 8, at most 20 minutes (waited seconds and load_flag
recorded). A run whose load1_after is >= 8 is redone once (both rows kept, the redo marked). SHA-256 of every frame
(the frames of the three thread counts must match; frame_is_main says whether it equals arm A's frame of this run of
the script) and of every decode (must equal the input). The declared decode figure (header byte 11) is on every
encode row. UTC timestamp and load1 on every row. Resumable at the unit (round, cell, arm).
usage: timing_e.py MAIN NEW CELLS ROWS.jsonl [ROUNDS]"""
import datetime, hashlib, json, os, random, re, subprocess, sys, tempfile, time

MAIN, NEW, CELLS, ROWS = sys.argv[1:5]
ROUNDS = int(sys.argv[5]) if len(sys.argv) > 5 else 5
ENV = {k: v for k, v in os.environ.items() if k not in ('KOLMO_REBUILD', 'KOLMO_MEMLIMIT')}
ARMS = [('A', MAIN, '-U'), ('A2', MAIN, '-U'), ('Boff', NEW, '-U'), ('Bon', NEW, '-Ue')]
cells = [l.strip() for l in open(CELLS) if l.strip() and not l.startswith('#')]
STEPS = [1048576, 1143481, 1246975, 1359835, 1482911, 1617126, 1763488, 1923097]
os.makedirs(os.path.dirname(os.path.abspath(ROWS)), exist_ok=True)
units = {}; main_sha = {}
if os.path.exists(ROWS):
    for l in open(ROWS):
        r = json.loads(l)
        if not r.get('redo'): units.setdefault((r['round'], r['file'], r['arm']), set()).add((r['op'], r['T']))
        if r['arm'] == 'A' and r['op'] == 'enc': main_sha[r['file']] = r['frame_sha256']
tmp = tempfile.mkdtemp(prefix='kcole')


def now(): return datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
def load1(): return float(subprocess.run(['sysctl', '-n', 'vm.loadavg'], stdout=subprocess.PIPE).stdout.split()[1])
def sha(p): return hashlib.sha256(open(p, 'rb').read()).hexdigest()


def timed(cmd, out):
    t0 = time.perf_counter()
    with open(out, 'wb') as o:
        p = subprocess.run(['/usr/bin/time', '-l'] + cmd, stdout=o, stderr=subprocess.PIPE, env=ENV)
    pw = time.perf_counter() - t0
    e = p.stderr.decode(errors='replace')
    m = re.search(r'([\d.]+) real\s+([\d.]+) user\s+([\d.]+) sys', e); rss = re.search(r'(\d+)\s+maximum resident set size', e)
    return p.returncode, float(m.group(1)) if m else -1.0, float(m.group(2)) + float(m.group(3)) if m else -1.0, int(rss.group(1)) if rss else -1, pw


def emit(row): open(ROWS, 'a').write(json.dumps(row) + '\n')


for rnd in range(ROUNDS):
    rg = random.Random(5700 + rnd)
    cs = cells[:]; rg.shuffle(cs)
    for ci, f in enumerate(cs):
        name = os.path.basename(f); h = sha(f); orig = os.path.getsize(f)
        if all(len(units.get((rnd, name, a[0]), ())) == 6 for a in ARMS): continue
        t0 = time.time(); flag = 0
        while load1() >= 8:
            if time.time() - t0 > 1200: flag = 1; break
            time.sleep(15)
        waited = round(time.time() - t0)
        k = (rnd + ci) % len(ARMS); arms = ARMS[k:] + ARMS[:k]
        if name not in main_sha:   # arm A's frame, untimed, so that frame_is_main is known whatever the arm order
            p = subprocess.run([MAIN, '-U', '-T1', '-c', f], stdout=subprocess.PIPE, env=ENV)
            main_sha[name] = hashlib.sha256(p.stdout).hexdigest()
        for arm, kb, lv in arms:
            if len(units.get((rnd, name, arm), ())) == 6: continue
            frame = os.path.join(tmp, 'f.kolmo'); fsha = {}
            base = {'round': rnd, 'arm': arm, 'file': name, 'level': lv, 'orig': orig, 'waited': waited, 'load_flag': flag}
            for T in (1, 4, 10):
                for redo in (0, 1):
                    l0 = load1(); rc, w, c, rss, pw = timed([kb, lv, '-T%d' % T, '-c', f], frame); l1 = load1()
                    fsha[T] = sha(frame); fb = open(frame, 'rb').read(48)
                    emit(dict(base, op='enc', T=T, rc=rc, wall=w, pwall=round(pw, 4), cpu=c, rss=rss, size=os.path.getsize(frame),
                              frame_sha256=fsha[T], frame_is_main=fsha[T] == main_sha[name], codec=fb[44] if len(fb) == 48 else -1,
                              declared=(STEPS[fb[11] & 7] << (fb[11] >> 3)) if len(fb) == 48 and fb[11] else 0,
                              load1=l0, load1_after=l1, utc=now(), redo=redo))
                    if l1 < 8: break
            for T in (1, 4, 10):
                out = os.path.join(tmp, 'd.raw')
                for redo in (0, 1):
                    l0 = load1(); rc, w, c, rss, pw = timed([kb, '-d', '-c', '-T%d' % T, frame], out); l1 = load1()
                    emit(dict(base, op='dec', T=T, rc=rc, wall=w, pwall=round(pw, 4), cpu=c, rss=rss, sha_ok=sha(out) == h,
                              frames_match=len(set(fsha.values())) == 1, load1=l0, load1_after=l1, utc=now(), redo=redo))
                    if l1 < 8: break
print('timing_e done:', ROWS)
