"""Public mechanism diagnostics only. All records are synthetic."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/b/data.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import hashlib

def noise(label,n):
    return hashlib.shake_256(b'4I.4B-TC-67/'+label.encode()).digest(n)

def cases():
    # These are two nested cuts of the same material.
    for n in (1536,16384):
        for label,raw in streams(n):
            assert len(raw)>=n
            yield f'{label}-{n}',raw[:n]

def streams(n):
    r=noise('chord',n+1200)
    yield 'chord',bytes((r[i%193]+r[500+i//193])%256 for i in range(n))
    yield 'tooth',bytes((i*17+i//413*91)%256 for i in range(n))
    yield 'light',bytes((r[i%307]+i//307*3+int(i%101==1))%256 for i in range(n))
    yield 'conflict',b''.join(bytes((a,a+1,a+4,b)) for a,b in
                                  ((r[i]%200,r[n-i]) for i in range(n//4+1)))
    yield 'inverse',bytes((-r[i%487] if i//487&1 else r[i%487])%256 for i in range(n))
    yield 'drum',bytes(r[(i%521+53*(i//521))%521] for i in range(n))
    yield 'ramps',bytes(((i%97)**2+(i//97)**2+i//19)%256 for i in range(n))
    yield 'math',b''.join(f'G[{i%93:02d}] *= a{r[i]%77};\n'.encode() for i in range(n//11+1))
    yield 'duet',b''.join(f'{i:04d} -> {"قطار" if r[i]%3 else "بريد"} {r[i]%15}…\n'.encode()
                           for i in range(n//10+1))
    yield 'dwell',b''.join(bytes((r[i+12],))*(3+(r[i]%144)) for i in range(n//3+1))
    yield 'trigger',bytes(r[i] if r[n-i]<15 else 0 for i in range(n))
    yield 'noise',noise('uniform',n)

def tiny():
    # 16 words. Integer alphabet values, not ASCII.
    for k,x in enumerate([(0,)*10,range(10),[1,3,5,7,9,11,13,15,20],
                           [250,253,0,3,6,9,12,15,18,21]]):
        yield 'ramp'+str(k),bytes(x)
    for k in range(4):
        yield 'offset'+str(k),bytes([0,1,4,9,8,8+k,9+k,12+k,17+k,16+k])
        yield 'cut'+str(k),bytes([0,1,2,3,4,5,k+1,k+2,k+3,k+4])
        yield 'noise'+str(k),bytes(v%3 for v in noise(f'tiny{k}',11))
