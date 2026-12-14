#!/usr/bin/env python3
"""Untimed size, restoration, determinism and cap ablations. Invoke from repo root."""
import argparse, csv, hashlib, os, sqlite3, struct, subprocess, sys
from pathlib import Path

sys.path.insert(0, str(Path('tests').resolve()))
import sqlite_reference as ref

P = argparse.ArgumentParser()
P.add_argument('stock')
P.add_argument('candidate')
P.add_argument('output', type=Path)
P.add_argument('--dev', type=Path, help='Optional existing benchmark/sqlite development corpus')
P.add_argument('--queue-log', type=Path)
P.add_argument('--group', choices=['predictors', 'stop', 'caps', 'all'], default='all')
a = P.parse_args()
env = {k:v for k,v in os.environ.items() if not k.startswith(('KOLMO_', 'P4_SQL_'))}
def run(exe, flags, mask=0, data=None):
    if a.queue_log:
        lines = a.queue_log.read_text().splitlines()
        if not lines or ' end ' not in lines[-1]:
            raise SystemExit('Paused for exclusive timing queue')
    out = subprocess.run([exe, '-q', '-c', *flags], input=data, capture_output=True,
                         env=dict(env, P4_SQL_MASK=str(mask)), check=True)
    return out.stdout, out.stderr.decode()
def read_modes(t):
    ng,i = ref.leb(t, 80, len(t))
    for _ in range(ng):
        _,i = ref.leb(t, i, len(t))
    ns,i = ref.leb(t, i, len(t))
    modes = []
    for _ in range(ns):
        _,i = ref.leb(t, i, len(t))
        modes.append(t[i])
        _,i = ref.leb(t, i + 1, len(t))
    return modes
sha = lambda b: hashlib.sha256(b).hexdigest()

# New fixture of real repository content, frozen before measurements.
def build_fixture(db, early=False):
    if db.exists(): db.unlink()
    con = sqlite3.connect(db)
    if early:
        con.execute('PRAGMA page_size=16384')
        con.execute('CREATE TABLE tall ('+', '.join('v%d'%j for j in range(16))+')')
        con.executemany('INSERT INTO tall VALUES('+','.join('?'*16)+')',
                        ((tuple(2**60+257*j+i for j in range(16))) for i in range(4096)))
    else:
        con.execute('CREATE TABLE docs(path TEXT, lineno INTEGER, body TEXT)')
        for name in ('README.md', 'docs/ACCEPTANCE.md', 'docs/LEVELS.md'):
            con.executemany('INSERT INTO docs VALUES(?,?,?)',
                            ((name,i,l) for i,l in enumerate(Path(name).read_text().splitlines(),1)))
    con.commit()
    assert con.execute('PRAGMA integrity_check').fetchall() == [('ok',)]
    con.close()

def cases():
    inputs=Path('build/p4inputs')
    inputs.mkdir(parents=True, exist_ok=True)
    if a.group in ('stop','all'):
        db=inputs/'tall.db'
        build_fixture(db,True)
        for bs in ('0.00390625','0.0625','0.125'):
            yield db,bs,None,(8,15)
    if a.group in ('predictors','all'):
        docs=inputs/'docs.db'
        build_fixture(docs)
        paths=[Path('tests/sqlite/adv-'+n+'.db') for n in ('counter','repeat','smooth')]
        paths += sorted(Path('tests/v12/codecs/sqlite/in').glob('sq-*'))
        paths += [docs,Path('README.md')]
        if a.dev:
            paths += [a.dev/n for n in ('kv_small_1k.db','sensors_32k.db')]
        for p in paths: yield p,None,None,(1,2,4,6,7,15)
    if a.group in ('caps','all'):
        for cap in ('256M','512M'):
            for n in ('repeat','smooth'):
                yield Path('tests/sqlite/adv-'+n+'.db'),None,cap,(1,2,4,15)
            db=inputs/'tall.db'
            build_fixture(db,True)
            yield db,'0.00390625',cap,(8,15)

def main():
    if not __debug__: raise SystemExit('Python asserts required')
    with a.output.open('w') as f:
        w=csv.writer(f, lineterminator='\n')
        w.writerow('file sha256 raw block_MiB cap T mask plain stock_e trial_e delta_e codec version mode2 mode3 mode4 plain_same restored threads_same py_layout candidate planned done lower proven frame_sha256'.split())
        for path,bs,cap,masks in cases():
            original=path.read_bytes()
            print(path.name, bs, cap, flush=True)
            mask_t1={}
            dec=['-d','-T1']+(['-M',cap] if cap else [])
            for th in (1,4,10):
                args=['-T%d'%th]+(['--block-size',bs] if bs else [])+dec[2:]+[str(path)]
                plain=run(a.stock,['-U']+args)[0]
                stock=run(a.stock,['-Ue']+args)[0]
                # All four enabled on the common unflagged branch.
                assert run(a.candidate,['-U']+args,15)[0]==plain
                assert run(a.candidate,['-Ue']+args,0)[0]==stock
                assert run(a.candidate,dec,data=stock)[0]==original
                for m in masks:
                    frame, trace=run(a.candidate,['-Ue']+args,m)
                    assert len(frame)<=len(plain)
                    assert run(a.candidate,dec,data=frame)[0]==original
                    if m==8: assert frame==stock
                    if m==15 and not bs and 7 in masks: assert frame==mask_t1[7]
                    if th==1: mask_t1[m]=frame
                    assert frame==mask_t1[m], (th,m,path,bs,cap)
                    version,modes,ref_ok='-',[],'-'
                    if frame[44]==53:
                        layout=run(a.candidate,['-T1','-d'],data=frame[52:])[0]
                        version=layout[4]
                        modes=read_modes(layout)
                        assert all(v<2 or (m & (1<<(v-2))) for v in modes)
                        assert ref.inverse(layout,len(original))==original
                        ref_ok=1
                    cert=['-']*5
                    for l in trace.splitlines():
                        if l.startswith('sql-cert '):
                            cert=list(map(int,l.split()[1:]))
                            candidate,n,done,lower,proven=cert
                            assert n==int.from_bytes(plain[20:24],'little') and done<=n
                            assert lower==32+20*n+sum(struct.unpack_from('<I',plain,36+16*i)[0]-4 for i in range(done))
                            if proven: assert done<n and len(frame)==candidate<lower<=len(plain)
                            else: assert done==n and len(frame)==min(candidate,len(plain))
                    w.writerow([path.name,sha(original),len(original),bs or 'auto', cap or 'auto',th,m,len(plain),len(stock),
                        len(frame),len(frame)-len(stock),frame[44],version,*(modes.count(v) for v in (2,3,4)),1,1,1,ref_ok,
                        *cert,sha(frame)])
                    f.flush()
if __name__=='__main__': main()
