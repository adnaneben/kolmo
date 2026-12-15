"""Phase 4I.4B D, deterministic exposed cases. Import never generates bytes."""
# SPDX-License-Identifier: Apache-2.0
import ast
import bz2
from hashlib import shake_256
from pathlib import Path
import sqlite3
import struct
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
KINDS = ('syllables','signed','parcel','mix','quantiles','opaque','punct',
         'weave','map','vector','spoof','absence')

def plan():
    for k in KINDS:
        for lv in (8,9,10):
            for arm in ('M','R','R0','Gate'):
                for e in ([0,1] if arm in ('M','Gate') else [0]):
                    for t in ([1,4,10] if e else [1]):
                        yield k,arm,lv,e,t
        yield k,'All',9,1,1
        yield k,'Clean',9,1,1

def entropy(k,n):
    return shake_256(('4i4bc-specialists-d01/'+k).encode()).digest(n)

def weave():
    # Reuse only the project's greedy LZW GIF writer. Synthesize new banding.
    tree=ast.parse((ROOT/'tests/test_srb.py').read_text())
    (f,)=[fn for fn in tree.body if isinstance(fn,ast.FunctionDef) and fn.name=='lzw']
    ns={}
    exec(compile(ast.Module(body=[f],type_ignores=[]),'project-lzw','exec'), ns)
    w,h=237,191
    pixels=bytes(((x//9+y//2)&7) ^ ((x+y*y//23)//17 & 7)
                 for y in range(h) for x in range(w))
    data=ns['lzw'](pixels,3,False,0)
    sub=b''.join(bytes([len(data[i:i+193])])+data[i:i+193] for i in range(0,len(data),193))
    return (b'GIF89a'+struct.pack('<HHBBB',w,h,0xf2,0,0)+bytes(range(24))+
            b','+struct.pack('<HHHHBB',0,0,w,h,0,3)+sub+b'\0;')

def database():
    db=sqlite3.connect(':memory:')
    try:
        db.executescript('PRAGMA page_size=2048; CREATE TABLE map(area, tile, lot, east, north);')
        db.executemany('INSERT INTO map VALUES (?,?,?,?,?)',
                       ((f'zone{i//179}',i//41,i%41,19*i%13007,(i//11)*17) for i in range(4907)))
        assert db.execute('pragma integrity_check').fetchone()==('ok',)
        return db.serialize()
    finally:
        db.close()

def pdf(e):
    body=zlib.compress(b''.join(b'%d %d m %d %d l S\n'%(v,23+i%119,200-e[i+1]//2,i%601)
                                 for i,v in enumerate(e[:6039])),6)
    objects=[b'<< /Type /Catalog /Pages 2 0 R >>',
             b'<< /Type /Pages /Count 1 /Kids [3 0 R] >>',
             b'<< /Type /Page /Parent 2 0 R /Resources << >> /MediaBox [0 0 400 800] /Contents 4 0 R >>',
             b'<< /Length %d /Filter /FlateDecode >>\nstream\n'%len(body)+body+b'\nendstream']
    doc=b'%PDF-1.4\n'
    xref=b'xref\n0 5\n0000000000 65535 f \n'
    for i,obj in enumerate(objects,1):
        xref+=b'%010d 00000 n \n'%len(doc)
        doc+=b'%d 0 obj\n'%i+obj+b'\nendobj\n'
    return doc+xref+b'trailer\n<< /Size 5 /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n'%len(doc)

def make(k):
    assert k in KINDS
    e=entropy(k,65000)
    if k=='weave':return weave()
    if k=='map':return database()
    if k=='vector':return pdf(e)
    if k=='spoof':return b'GIF89aBZh11AY&SY'+e[:22222]
    if k=='absence':return b''.join(b'palette.%03d = #%02x8800\n'%(i,v)
                                    for i,v in enumerate(e[:2000]))
    if k=='mix':return make('signed')+b'\n%%BETWEEN%%\n'+make('syllables')
    if k=='syllables':
        raw=bytes((b'aeiou'[v%5] if i%3==1 else b'drvzxt'[v%6])
                  if i%9!=8 else 32 for i,v in enumerate(e))
    if k=='signed':
        raw=b''.join(b'%+06d|%+05d,%d\n'%(i*(-1 if i%2 else 1),(v-130)*7,e[i+1])
                     for i,v in enumerate(e[:3657]))
    if k=='parcel':
        raw=b''.join(b'parcel %02x/%d crane %c%d lot %04x#%04x\n'%
                     (v,i,65+v%26,v%11,i*103%65536,(v^i)*7%65536)
                     for i,v in enumerate(e[:2261]))
    if k=='quantiles':raw=bytes((v//23)<<4 for v in e)
    if k=='opaque':raw=e
    if k=='punct':raw=bytes(b'AEIOU;;:~~*()@'[v%14] for v in e)
    return bz2.compress(raw,compresslevel=6)
