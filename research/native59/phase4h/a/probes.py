"""Finite, disjoint from the comparison, generated compatibility witnesses.
Use only as controls. No routing decisions or timings derive from these cases.
"""
import bz2
import json
from pathlib import Path
import struct
import sys
import zlib
from control import run, invoke, decode, check, digest, layout, SYSTEMS, DIRECT


def words(count):
    state = 0x4a31b9
    deck = b'pine ship mouse amber tin coal foam phase old sled hail pond frost bank dusk moth'.split()
    text = bytearray()
    for i in range(count):
        state ^= (state << 13) & 0xffffffff
        state ^= state >> 17
        state ^= (state << 5) & 0xffffffff
        text.extend(deck[state>>28])
        text.extend(b'\n' if i%12 == 11 else b' ')
    return bytes(text)


def pdf():
    content = zlib.compress(b''.join(b'% '+line+b'\n' for line in words(76000).splitlines()), 6)
    objects = [b'<< /Type /Catalog /Pages 2 0 R >>',
               b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
               b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 400] /Resources <<>> /Contents 4 0 R >>',
               b'<< /Filter /FlateDecode /Length %d >>\nstream\n'%len(content)+content+b'\nendstream']
    f = b'%PDF-1.4\n%\xbe\xfa\xdf\xef\n'
    xref = b'xref\n0 5\n0000000000 65535 f \n'
    for j, obj in enumerate(objects):
        xref += b'%010d 00000 n \n'%len(f)
        f += b'%d 0 obj\n'%(j+1)+obj+b'\nendobj\n'
    return f+xref+b'trailer\n<< /Root 1 0 R /Size 5 >>\nstartxref\n%d\n'%len(f)+b'%%EOF\n'


def boundary(out, arm, x, f, threads):
    codec,pin = DIRECT.get(arm, (0,arm))
    n = len(x)
    rows = {}
    for edit,z in [('truncated',f[:-1]), ('tail',f+b'\x01')]:
        status, raw = decode(out, arm, z, n, threads)
        rows[edit] = [status, digest(raw) if not status else None]
        check(status or (codec and raw == x), 'unexpected suffix behavior')
    if not codec:
        rc,raw,_ = invoke(out,pin,'clean','decode',0,9,threads,False,n,f,n-1)
        check(rc < 0 and not raw, 'short destination')
        rows['decode_short'] = rc
    for key,cap in [('exact',len(f)),('one_short',len(f)-1)]:
        rc,y,_ = invoke(out,pin,'clean','encode',codec,9,threads,False,n,x,cap)
        check((rc <= 0 and not y) or (len(y) == rc <= cap), 'partial output')
        rows['encode_'+key] = {'rc':rc}
        if rc > 0:
            check(y == f, 'cap-dependent success')
            rows['encode_'+key].update(frame=digest(y),readers_checked_by_parent=True)
    return rows


def trials(which):
    if which == 'bounds':
        for arm in SYSTEMS:
            yield ('empty',b'',arm,9,1,False)
        text = words(1371)
        for arm in (*SYSTEMS,'CM','CR','C0'):
            yield ('word16',text,arm,9,1,False)
        numeric = b''.join(struct.pack('<I',(i*i+413)%19031) for i in range(4217))
        for arm in SYSTEMS:
            yield ('curve',numeric,arm,5,1,False)
    elif which == 'rebuild':
        stream = bz2.compress(words(10821), compresslevel=5)
        for key,data,level in [('member',stream,9),('flate',pdf(),10)]:
            for arm in SYSTEMS:
                yield (key,data,arm,level,1,False)
            for t in (1,4,10):
                yield (key,data,'M',level,t,True)
    else:
        raise ValueError(which)


def main(out, which):
    by_case = {}
    records = []
    for key,data,arm,level,t,rb in trials(which):
        y,raw,detail = run(out,arm,data,level,t,rebuild=rb)
        check(y and data == raw, 'missing output')
        row = dict(case=key,n=len(data),arm=arm,level=level,threads=t,rebuild=rb,bytes=len(y),
                   input_sha256=digest(data),frame_sha256=digest(y),**detail)
        check(by_case.setdefault((key,arm,rb),y) == y, 'team-dependent output')
        for block in row['blocks']:
            if block['codec'] in (20,58):
                child = y[block['coded_offset']:][:block['coded_bytes']]
                block['nested'] = layout(child,struct.unpack_from('<Q',child,12)[0])
        if key == 'word16':
            row['boundary'] = boundary(out,arm,data,y,t)
        print(key,arm,level,t,rb,len(data),len(y),row['route'],
              [(a,v) for a,v in detail['readers'].items() if type(v) == int],
              row.get('boundary',''),flush=True)
        records.append(row)
    name = out / (which+'.jsonl')
    name.write_text(''.join(json.dumps(r,sort_keys=True,separators=(',',':'))+'\n' for r in records))


if __name__ == '__main__':
    main(Path(sys.argv[1]),sys.argv[2])
