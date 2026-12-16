"""New exposed generators for the supplemental stock path panel."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/e/path/recipes.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import hashlib,struct
M=1024*1024
pins=('M','R','R0')
def plan():
    for pin in pins:
        for kind in ('loom','patch'):
            for n in [M-1,M,M+1,4*M-1,4*M+1,64*M+173]:
                for t in (1,4,10):
                    yield pin,'buffer',kind,1,t,n
            for path in ('file','pipe'):
                yield pin,path,kind,1,1,3*M+43

def make(kind,n):
    out=bytearray()
    key=b'kbc-path-lab-v2/'+kind.encode()
    if kind=='loom':
        # A woven raster of varying widths. Rotate each color channel in alternate bands.
        colors=bytes((119*(i//33)+97*(i%5)+i//191)&255 for i in range(5327))
        for row in range((n+5326)//5327):
            k=(row//7*11)%5327
            stripe=colors[k:]+colors[:k]
            out.extend(stripe if row%11 else stripe[::-1])
    else:
        assert kind=='patch'
        # Simulated deltas in a binary block store. Every seventh extent is independent.
        pages=[hashlib.shake_256(key+bytes([i])).digest(4096) for i in range(83)]
        for j in range((n+4095)//4096):
            body=hashlib.shake_256(key+struct.pack('<I',j)).digest(4096) if j%7==4 else pages[(j*j+13*j)%83]
            out.extend(body)
            struct.pack_into('<Q',out,4096*j+(j*953)%4089,0xbbeeca0300000000+j)
    del out[n:]
    return bytes(out)
