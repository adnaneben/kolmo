"""Build small deterministic PDF-like stream documents. No external data."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4cdef/pdf-repeat/cases.py: refusing python -O; its checks are assert statements')
from hashlib import shake_256
from pathlib import Path
import subprocess
import zlib

def noise(key,n):
    return shake_256(key.encode()).digest(n)

def pack(x,level=6,strategy=0):
    c=zlib.compressobj(level,zlib.DEFLATED,15,8,strategy)
    return c.compress(x)+c.flush()

def pdf(parts):
    parts=list(parts)
    result=bytearray(b'%PDF-1.6\n')
    for j,part in enumerate(parts,1):
        data,extra=part if isinstance(part,tuple) else (part,b'')
        result+=b'%d 0 obj\n<< /Length %d /Filter /FlateDecode '%(j,len(data))
        result+=extra+b' >>\nstream\n'+data+b'\nendstream\nendobj\n'
    return bytes(result+b'%%EOF\n')

def cases():
    base=noise('prefix',5120)+bytes(range(97))*127
    a=pack(base)
    b=pack(noise('another',5120)+bytes(range(51))*201,9)
    assert len(a)>1024 and len(b)>1024
    yield 'repeat',pdf([a]*24),{}
    yield 'alternating',pdf([a,b]*10),{}
    yield 'unique',pdf(pack(noise(f'input-{j}',5120)+bytes(range(64))*97) for j in range(48)),{}
    yield 'same-content',pdf([pack(base,j) for j in (1,6,9)]*4),{}
    # Consecutive +1,-2,+1 differences leave both Adler accumulators unchanged.
    original=b'M'*8192
    alt=original[:-16]+b'NKN'+original[-13:]
    x,y=pack(original,0),pack(alt,0)
    assert len(x)==len(y) and x!=y and x[:8]==y[:8] and x[-4:]==y[-4:]
    yield 'collision',pdf([x,y,y,x,x]),{}
    yield 'collision-churn',pdf([x,y]*16),{}
    third=pack(original[:-16]+b'OIO'+original[-13:],0)
    assert len(third)==len(x) and third[-4:]==x[-4:]
    yield 'three-way-churn',pdf([x,y,third]*10),{}
    expensive=pack((bytes(range(32))+b'bbbbbt')*599,6,zlib.Z_HUFFMAN_ONLY)
    yield 'multi-trial',pdf([expensive]*8),{}
    yield 'gate-inclusive',pdf([a]*4),dict(gate=len(a))
    yield 'gate-exclusive',pdf([a]*4),dict(gate=len(a)+1)
    yield 'inflate-short',pdf([a]*4),dict(inflate=len(base)-1)
    yield 'inflate-exact',pdf([a]*4),dict(inflate=len(base))
    layout=pdf([a]*4)
    yield 'layout-2',layout,dict(layout=len(layout)+2*(len(base)-len(a)))
    yield 'layout-2-minus',layout,dict(layout=len(layout)+2*(len(base)-len(a))-1)
    yield 'default-only',pdf([a]*4),dict(kinds=1)
    yield 'stored-only',pdf([a]*4),dict(kinds=32)
    yield 'keep-reject',pdf([a]*8),dict(reject=1)
    # Reject all matches so every eligible stream fits the same body bound.
    # Work charges alone must stop this document before its end.
    raw=noise('cap',4096)+bytes(1024*1024)
    limited=pdf([pack(raw)]*100)
    yield 'work-stop',limited,dict(reject=1,layout=len(limited)+len(raw))
    # Same bytes, different nearby dictionaries. Context must be recomputed.
    t1=b'%!font eexec\n'+b'\x01\x02\x03\x04'+noise('font',5000)
    z=pack(t1)
    yield 'type1-context',pdf([(z,b'/Length1 13 /Length2 5004'),(z,b'/Length1 0 /Length2 0')]*3),{}
    damaged=a[:-1]+bytes([a[-1]^1])
    yield 'bad-trailer',pdf([a,damaged,a]),{}
    c=zlib.compressobj(6)
    flush=c.compress(base[:4000])+c.flush(zlib.Z_SYNC_FLUSH)+c.compress(base[4000:])+c.flush()
    yield 'no-match',pdf([flush]*3),dict(kinds=63)
    yield 'reflate-fallback',pdf([flush]*3),{}
    # Only the six pre-existing, public repository test files. Never discover new inputs.
    pin='8e2d15029a09eebb9060f473a774c944774304c8'
    for name in ('dct','fonts','other_encoders','smooth_dct','zlib_settings','zlib_strategies'):
        path=Path('tests/pdfflate')/(name+'.pdf')
        yield path.name,subprocess.check_output(['git','show',pin+':'+str(path)]),{}
