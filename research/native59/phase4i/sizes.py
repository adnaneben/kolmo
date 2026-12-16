"""Supplementary generated threshold controls. One off-score original family.
Stock buffer only. Main and R, T1 level 1 for large sizes, T4 for cap axis.
"""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i/sizes.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from lab import *
from itertools import chain
MIB=1<<20
SIZES=sorted({1,1024,3072,16384,4*MIB,16*MIB}.union(
    n+s for n in [4096,65536,131072,262144,MIB,2*MIB,8*MIB,64*MIB] for s in [-1,0,1]))
def source(n):
    # Fixed binary plus log stripes, repeated with varying suffixes.
    u=hashlib.shake_256(b'4i/sizes/stripe').digest(2048)+b'entity 1\t-122.9  data record x\n'*63
    tile=b''.join(u+hashlib.sha256(k.to_bytes(2,'little')).digest() for k in range(137))
    return (tile*(1+n//len(tile)))[:n]
def execute(d,mode):
    out=d.parent/('sizes-'+mode+'.jsonl')
    done={json.loads(line)['plan']['id'] for line in out.read_text().splitlines()} if out.exists() else set()
    for n in SIZES:
        if (n>=(4<<20))!=(mode=='large'):continue
        x=source(n)
        item=dict(id='stripe-'+str(n),kind='binary-log',seed='4i/sizes/stripe',category=13,split='size')
        tests=[(1,1,1024)]
        if n in (4096,262144):tests += [(9,4,k) for k in (256,512,1024)]
        for l,t,m in tests:
            for pin in ['M','R']:
                r=cell(item,x,pin,l,t,mem=m*MIB)
                if r['id'] in done:continue
                try:
                    o,f=system(d,r,x)
                except ValueError as exc:
                    if exc.args[0]!=('encode',-12,r['id'],pin,0) or l!=9 or m>=1024:raise
                    f=None
                    o=dict(id=r['id'],status='unsupported',reason='memory admission -12',workers=None,
                        size=None,wire=None,restored=None,calls=[],eligible=[],alternatives=[],blocks=[])
                with out.open('a') as fp:fp.write(encode(dict(plan=r,obs=o)))
                del o,f
        print(n,flush=True)
if __name__=='__main__':
    if not __debug__ or not (sys.argv[2] in ('small','large')):
        raise SystemExit('assertions required and valid arguments')
    execute(Path(sys.argv[1]),sys.argv[2])
