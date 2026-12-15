"""Licensed synthetic controls and a fixed diagnostic matrix. No private or transfer files."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import sqlite3
import struct
import tempfile
from pathlib import Path

PAGES = tuple(512 << i for i in range(8))
IMAGES = ['gate-minus', 'gate', 'gate-plus', 'rain', 'tile', 'ripple', 'pam',
          'tiff', 'npy', 'bmp24', 'pnm16']
TEXT = ['xml-minus', 'xml', 'xml-plus', 'multilingual', 'dump', 'dictionary', 'records', 'table']
DB = [f'pages-{p}' for p in PAGES] + ['wal', 'reserved', 'incomplete']
LEAVES = ['gate', 'rain', 'tile', 'ripple']
MEM = 1 << 30

def seed(k):
    return '4I/D/' + k

def noise(k, n):
    return hashlib.shake_256(seed(k).encode('ascii')).digest(n)

def specs():
    for system in ('M', 'R'):
        for k in IMAGES:
            yield system,k,9,1,'plain',0
        for k in ('gate','rain','tile','ripple','pam'):
            yield system,k,10,1,'plain',0
        yield system,'gate',8,1,'plain',0
        for t in (4,10):
            yield system,'gate',9,t,'plain',0
        # Random pixels avoid a row-aligned graph. Vary first-block pixel overlap only.
        for ov in (65535,65536,65537):
            yield system,'rain',9,1,'plain',ov+64
        for k in TEXT:
            for level in ((6,8,9,10) if k in ('dump','dictionary') else (6,9)):
                yield system,k,level,1,'plain',0
        for k in DB:
            yield system,k,10,1,'plain',0
            if system == 'M':
                yield system,k,10,1,'rebuild',0

def key(spec):
    return 'D.'+'.'.join(map(str,spec))

def pgm(k):
    if k.startswith('gate'):
        # Pixel count stable, valid P5 comment controls file size.
        w,h = 256,511
        pad = {'gate-minus':255,'gate':256,'gate-plus':257}[k]
        eta = noise('terraces',w*h)
        p = bytes((x//6 + (y*y//128) + (x*y//512) + eta[y*w+x]%6)%256
                  for y in range(h) for x in range(w))
    else:
        w,h,pad = 331,417,64
        d = noise(k,w*h)
        if k == 'rain':
            p = d
        elif k == 'tile':
            p = bytes([37])*(w*h)
        else:
            assert k == 'ripple'
            p = bytes(((x*x+y*y)//73 + (d[y*w+x]&3))%256 for y in range(h) for x in range(w))
    suffix = f'\n{w} {h}\n255\n'.encode()
    head = b'P5\n#' + b'i'*(pad-4-len(suffix)) + suffix
    assert len(head)==pad
    return head+p

def image(k):
    if k.startswith('gate') or k in LEAVES:
        return pgm(k)
    w,h = 257,517
    d = noise(k,w*h)
    mono = bytes((i%w + (i//w)%19 + (a&7))%256 for i,a in enumerate(d))
    if k == 'pam':
        return b'P7\nWIDTH 257\nHEIGHT 131\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n' + b''.join(
            bytes((p,255-p,p//2,i%256)) for i,p in enumerate(mono[:w*131]))
    if k == 'npy':
        s = b"{'descr': '|u1', 'fortran_order': False, 'shape': (517, 257), }"
        return b'\x93NUMPY\1\0\x76\0'+s.ljust(117)+b'\n'+mono
    if k == 'tiff':
        tags = [(256,4,w),(257,4,h),(258,3,8),(259,3,1),(262,3,1),(273,4,122),
                (277,3,1),(278,4,h),(279,4,len(mono))]
        return b'II*\0\x08\0\0\0\x09\0'+b''.join(struct.pack('<HHII',t,u,1,v)
                 for t,u,v in tags)+bytes(4)+mono
    if k == 'bmp24':
        h = 180
        raw = b''.join(b''.join(bytes((v,20,v)) for v in mono[y*w:(y+1)*w])+b'\0' for y in range(h))
        return struct.pack('<2sIII IiiHHIIiiII',b'BM',54+len(raw),0,54,40,w,h,1,24,0,len(raw),0,0,0,0)+raw
    assert k=='pnm16'
    return b'P5\n257 517\n65535\n'+b''.join(struct.pack('>H',(i*53+v)%65536) for i,v in enumerate(mono))

def text(k):
    if k.startswith('xml'):
        n = {'xml-minus':65535,'xml':65536,'xml-plus':65537}[k]
        body = ''.join(f'<s:p a="{i}">station {i%7}</s:p>' for i in range(2100))
        x = ('<s:rail xmlns:s="urn:rail">'+body+'</s:rail>').encode()
        assert len(x)<n
        return x.ljust(n)
    if k=='dump':
        return ('CREATE TABLE t (n INT, a TEXT, b BLOB);\n'+''.join(
            f"INSERT INTO t VALUES ({i},'L''été رقم {i%19}',"+('NULL' if i%3 else "X'00ff'")+');\n'
            for i in range(1350))).encode('utf8')
    if k in ('multilingual','dictionary'):
        words = ('وصف المسارات حركة المحطات المجموعات الاتجاهات المنافذ الشمالية ". الحرارة رحلات الجداول المسافات'
                 if k=='multilingual' else 'switchboard transition distance reversal traversals temperature freight signals intervals')
        vocab = words.replace('". ','').split()
        return ' '.join(vocab[c%len(vocab)] for c in noise(k,9000)).encode('utf8')
    if k=='records':
        return ''.join('{"rail":%d,"trip":%d,"status":"board"}\n'%(i%241,i) for i in range(2000)).encode()
    assert k=='table'
    return ''.join(f'{i},"station,{i%16}",{i*17},{i%23}\n' for i in range(3000)).encode()

def checksum(x, state=(0,0)):
    a,b = state
    for v,w in struct.iter_unpack('<II',x):
        a = (a+v+b)&0xffffffff
        b = (b+w+a)&0xffffffff
    return a,b

def wal(raw,p):
    # Deterministic valid SQLite WAL from whole pages of the generated database.
    salt = noise('wal',8)
    h = struct.pack('>IIII',0x377f0682,3007000,p,0)+salt
    state = checksum(h)
    out = bytearray(h+struct.pack('>II',*state))
    for i in range(len(raw)//p):
        data = raw[i*p:(i+1)*p]
        x = struct.pack('>II',i+1,(i+1 if (i+1)*p==len(raw) else 0))
        state = checksum(x+data,state)
        out += x+salt+struct.pack('>II',*state)+data
    return bytes(out)

def database(k):
    p = int(k[6:]) if k.startswith('pages-') else 4096
    with tempfile.TemporaryDirectory() as tmp:
        f = Path(tmp)/'d.db'
        con = sqlite3.connect(str(f))
        try:
            con.execute('PRAGMA page_size='+str(p))
            con.execute('CREATE TABLE rail(k INTEGER PRIMARY KEY,a INTEGER,b INTEGER,c REAL,d BLOB)')
            con.executemany('INSERT INTO rail VALUES(?,?,?,?,?)',
                ((i,44000+i,i%730,i/8,noise('pageblob',12341) if i==16 else None)
                 for i in range(2300)))
            con.execute('CREATE INDEX trip ON rail(a,b)')
            con.commit()
            assert con.execute('PRAGMA integrity_check').fetchall()==[('ok',)]
        finally:
            con.close()
        raw = f.read_bytes()
    assert len(raw)%p==0
    if k=='wal':
        return wal(raw,p)
    if k=='reserved':
        return raw[:20]+b'\x01'+raw[21:]  # deliberate negative, no claim of validity
    if k=='incomplete':
        return raw[:-1]
    return raw

def generate(k):
    assert k in IMAGES+TEXT+DB
    return image(k) if k in IMAGES else text(k) if k in TEXT else database(k)
