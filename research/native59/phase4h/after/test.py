"""Post-confirmation diagnosis. Never touch the locked transfer inputs."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/after/test.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import hashlib
import json
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from a import control
from system import product, sha
n=52224


def generate(key):
    rand=hashlib.shake_256(('4h-final-check/'+key).encode()).digest(n)
    p=bytearray(b if i%16<3 else 0 for i,b in enumerate(rand))
    if key=='one':
        p[n//2+7]=127
    if key=='strike':
        p[n//2+3:n//2+16]=bytes(range(1,14))
    if key=='pages':
        for i in range(0,n-4096,4096):
            p[i+513:i+1003]=rand[i+513:i+1003]
    if key=='island':
        p[n//3:2*n//3]=rand[n//3:2*n//3]
    if key=='bars':
        for i in range(0,n,256):
            p[i+85:i+170]=rand[i+85:i+170]
    assert len(p)==n
    return bytes(p)


def diagnostic(a):
    for key in ['steady','one','strike','pages','island','bars']:
        x=generate(key)
        row=dict(key=key,n=n,source=sha(x))
        for arm in ['M','R']:
            frame,y,details=control.run(a,arm,x,9,1)
            assert y==x
            row[arm]=dict(size=len(frame),wire=sha(frame),restored=sha(y),route=details['route'])
        first=product(a,'M',key,x,'T',9,1)
        pick=first['trace']['pick']
        second=first
        scanned=stride=proven=0
        if pick[0]==ord('j'):
            # Deterministic reimplementation of the picker’s residue-count test.
            best=-1
            for w in (2,3,4,5,6,8,10,12,16,20,24,32):
                loc=[(n//w-8)*q//3+h for q in range(4) for h in range(8)]
                count=sum(all(x[i*w+c]==x[c] for i in loc) for c in range(w))
                if 100*count//w>best:
                    best,stride=100*count//w,w
            assert best==pick[3]
            mask=[True]*stride
            for i in range(stride,n):
                c=i%stride
                scanned+=1
                if x[i]!=x[c]:
                    mask[c]=False
            proven=sum(mask)
            if proven*2<stride:
                second=product(a,'M',key,x,'P',9,1)
        row.update(T=first,veto=second,extra_positions=scanned,stride=stride,
                   constant=proven,delta=second['size']-first['size'])
        print(json.dumps(row,sort_keys=True,separators=(',',':')),flush=True)


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    diagnostic(Path(sys.argv[1]))
