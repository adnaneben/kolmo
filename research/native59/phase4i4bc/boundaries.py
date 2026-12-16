"""Post-screen 4I.4C falsification only. No extra votes for admission."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/boundaries.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from measure import *
from f.d2 import decode
def probes():
    for width in (2,4,8):
        for count in (0,1,2,3,127,128,129):
            yield (f'spike{width}x{count}',16384*width,width,count)
    for n in (4095,4096,4097,65535,65536,65537,131071,131072,131073,262143,262144,262145,1048575,1048576,1048577):
        yield ('edge%d'%n,n,4,1)
    yield ('watermark',16*1024,8,-1)
    yield ('flat',8192,2,-2)
    yield ('s3',67108865,4,-3)
def sample(n,w,m):
    if m==-3:
        return (bytes((i*17+i//9)%251 for i in range(131071))*514)[:n]
    if m==-2:return bytes(n)
    if m==-1:return random.Random(994803).randbytes(n)
    # Final three gap positions test varint transitions. Constant acceleration
    # punctuated by occasional slope discontinuities of alternating sign.
    shocks=[128+2,128+2+1+127,128+2+1+127+1+128]+[500+119*i for i in range(126)]
    shocks={i:(1 if j%2 else -1)*(2**(w*8-2)+63+j) for j,i in enumerate(shocks[:m])}
    step=119 if w==2 else 25231
    y=337
    data=bytearray()
    for i in range(n//w+1):
        step+=shocks.get(i,0)
        y=(y+step)%(1<<(w*8))
        data+=y.to_bytes(w,'little')
    return bytes(data[:n])
def cells():
    for key,n,w,m in probes():
        for a in ['M','N']:
            for l in ([1] if key=='s3' else [7,8,9,10]):
                for t in ([1,2,4,10] if key in ('spike2x1','spike4x3','spike8x2','edge4096','edge65536','edge1048576','s3') else [1]):
                    yield key,n,w,m,a,l,t
def execute(lo,hi):
    last=None
    for key,n,w,m,a,l,t in list(cells())[lo:hi]:
        if last!=key:x=sample(n,w,m);last=key
        pt=T/(f'aux-{key}-{a}-{l}-{t}.json')
        if pt.exists():continue
        pt.with_suffix('.attempt').touch(exist_ok=False)
        row=run(x,a,l,t,key,True)
        if row['route']=='periodic':
            f=(T/'wire'/f'{key}-{l}-{t}.d2').read_bytes()
            assert decode(f,n,l)==x and sha(f)==row['wire']
        pt.write_text(json.dumps(dict(key=key,**row),separators=(',',':'))+'\n')
def audit(path):
    plan=list(cells())
    rows=[json.loads(line) for line in path.read_text().splitlines()]
    by={(r['key'],r['arm'],r['level'],r['t']):r for r in rows}
    assert len(plan)==len(rows)==len(by)<=480
    for key,n,w,m,a,l,t in plan:
        r=by[key,a,l,t]; x=by[key,'M',l,t]; u=by[key,a,l,1]
        assert r['source']==r['restored']==x['source'] and r['n']==n
        assert r['wire']==u['wire'] and r['size']==u['size'] and r['trace_equal']
        if r['route']=='periodic':
            b=r['model']
            assert a=='N' and b[l-7]==r['size'] and 8*b[1]<=b[4]<n
        else:assert x['wire']==r['wire']
    sel=[r for r in rows if r['route']=='periodic']
    print('Auxiliary checked',len(rows),'D2',len(sel),'growth vs M',sum(r['size']>by[r['key'],'M',r['level'],r['t']]['size'] for r in sel))
def collate_aux():
    path=E/'aux.jsonl'
    path.write_text(''.join((T/f'aux-{k}-{a}-{l}-{t}.json').read_text() for k,n,w,m,a,l,t in cells()))
    audit(path)
if __name__=='__main__':
    if sys.argv[1]=='run':execute(*map(int,sys.argv[2:]))
    elif sys.argv[1]=='collect':collate_aux()
    elif sys.argv[1]=='audit':audit(E/'aux.jsonl')
    else:print(len(list(cells())))
