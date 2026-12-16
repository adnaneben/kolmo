"""Pinned system and old research controls. Save private replay bytes only to scratch."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/control_panel.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import json
import os
from pathlib import Path
import subprocess as sp
import sys
from hashlib import sha256
import panel
from a import control
import identity
# D160-1 (2026-12-16): every row records `exe`, the SHA-256 of the binaries that made it, and an
# existing row is reused only when they match (identity.py). Committed evidence predates this.

def sha(x):
    return sha256(x).hexdigest()


def prior(d, label, threads, x):
    exe, mode = {'A':('A','4'), 'H':('H','safe'), 'noMix':('H','off')}[label]
    (d/'raw').write_bytes(x)
    path = d/'old'
    restored = d/'old.inverse'
    result = sp.check_output([d/exe,mode,str(threads),d/'raw',path],
                              env=dict(os.environ,H_RESTORED=str(restored)))
    wire = path.read_bytes()
    fields = result.decode().split()
    assert int(fields[3]) == len(wire)
    return wire, restored.read_bytes(), dict(route='P4X1',worker=fields,cap=2*len(x)+4096,
                                             costs=dict(private=20,coded=len(wire)-20))


def cells(stage, keys):
    for key in keys:
        if stage in ('fit','transfer'):
            for arm in ('M','R','R0','CM','CR','C0','LM','HM','XM','A','H','noMix'):
                if arm in ('LM','HM','XM') and key in ('empty','one'):
                    continue
                yield key,arm,9,1,False
        elif stage=='edge':
            for arm in ('M','R','R0'):
                yield key,arm,9,1,False
        else:
            for arm in ('M','R','R0'):
                yield key,arm,8,1,False
                if key in ('ties','events','offset','weights','arm','drift','dna','wav'):
                    for t in (4,10):
                        yield key,arm,9,t,False
                    for lev in range(1,8):
                        yield key,arm,lev,1,False
                    yield key,arm,10,1,False
                    if arm=='M':
                        yield key,arm,9,1,True


def binaries(d,a,arm):
    if arm in ('H','A','noMix'):
        return [d/{'A':'A','H':'H','noMix':'H'}[arm]]
    return [a/pin/variant for pin in control.SYSTEMS for variant in ('clean','diagnostic')]


def run(d,a,stage,keys):
    last = None
    for key,arm,lev,t,rebuild in cells(stage, keys):
        if key != last:
            seed,x = panel.generate(key)
            last = key
        tag = f'{key}.{arm}.{lev}.{t}.{int(rebuild)}'
        exe = identity.identity(d, binaries(d,a,arm))
        if identity.reuse(d/(tag+'.json'), exe):
            continue
        if arm in ('H','A','noMix'):
            z,y,info = prior(d,arm,t,x)
        else:
            z,y,info = control.run(a,arm,x,lev,t,rebuild=rebuild)
        assert (z is None and y is None) or (z and y == x and sha(x)==sha(y))
        if z:
            (d/(tag+'.bin')).write_bytes(z)
        r = dict(stage=stage,key=key,arm=arm,level=lev,t=t,rebuild=rebuild,seed=seed,
                 n=len(x),source=sha(x),size=len(z) if z else None,wire=sha(z) if z else None,
                 restored=sha(y) if z else None,**info)
        r['exe'] = exe
        (d/(tag+'.json')).write_text(json.dumps(r,sort_keys=True)+'\n')
        print(tag, r['size'], info['route'],flush=True)


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    d,a,stage = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
    keys = sys.argv[4:] or getattr(panel,stage)
    run(d,a,stage,keys)
