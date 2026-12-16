"""Project-authored generated inputs. Catalog is metadata only."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/families.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import bz2, hashlib, io, json, lzma, math, random, sqlite3, struct, tarfile, zlib
from pathlib import Path
D=Path(__file__).resolve().parent
groups = [
 'epigraph atomfeed manpage syllabary ical',
 'ddlgraph auditview grantplan windowsql trigram',
 'ndjson syslog tabular fixedquote ndtrace',
 'sessions merkle geopairs archivefts molecule',
 'checker sprite spectrum netpbm stripes',
 'macpaint fax deflate xz icon',
 'typeset gradients formfield pagenums pdfmask',
 'square pcmstereo yuvbars ulaw pulse',
 'cadence angle impulses trajectory encoder',
 'halfvec weights f32 csr lut',
 'golang asm javascript lua bytecode',
 'rna archive subtitles bdf mixed',
 'one randbytes steps nearcycle skew'
]
def catalog():
    for c,line in enumerate(groups,1):
        for i,k in enumerate(line.split()):
            yield dict(key=k,category=c,split='dev' if i<3 else 'fresh',
                       seed=int.from_bytes(hashlib.sha256(('4I.4BC/'+k).encode()).digest()[:8],'little'),
                       license='original synthetic controls, Apache-2.0')
def words(fmt,vals):
    a=list(vals)
    return struct.pack('<'+fmt*len(a),*a)
def db(k,r):
    con=sqlite3.connect(':memory:')
    con.execute('PRAGMA page_size=1024')
    if k=='sessions':
        con.execute('CREATE TABLE visit(stamp text, user int, dur real)')
        con.executemany('INSERT INTO visit VALUES (?,?,?)',(('2024-10-%02d'%(i%27+1),r.randrange(101),r.random()*2) for i in range(450)))
    if k=='merkle':
        con.execute('CREATE TABLE nodes(h blob primary key, parent int)')
        con.executemany('INSERT INTO nodes VALUES (?,?)',((r.randbytes(32),i//2) for i in range(180)))
    if k=='geopairs':
        con.execute('CREATE TABLE link(a int,b int, cost int, UNIQUE(a,b))')
        con.executemany('INSERT INTO link VALUES (?,?,?)',((i//13,i%13,(i*7)%19) for i in range(540)))
    if k=='archivefts':
        con.execute('CREATE VIRTUAL TABLE idx USING fts5(terms)')
        con.executemany('INSERT INTO idx VALUES (?)',((' '.join(r.sample("long short end point deep high surface broad peak".split(),4)),) for _ in range(200)))
    if k=='molecule':
        con.execute('CREATE TABLE molecules(mass real, props blob)')
        con.executemany('INSERT INTO molecules VALUES (?,?)',((r.gauss(8,1),bytes([i%29])*r.randint(19,111)) for i in range(172)))
    con.commit()
    assert con.execute('PRAGMA integrity_check').fetchall()==[('ok',)]
    result=con.serialize()
    con.close()
    return result
def pdf(k,r):
    ops=[]
    if k=='typeset':ops=['BT /F 10 Tf 50 750 Td']+['(Station %03d, %d) Tj 0 -12 Td'%(i,r.randrange(300)) for i in range(56)]+['ET']
    if k=='gradients':ops=['%.5f 0.3 0.6 rg %d 21 1 600 re f'%(i/550,i) for i in range(550)]
    if k=='formfield':ops=['%d %d 15 15 re S'%(i%16*32,i//16*33) for i in range(300)]
    if k=='pagenums':ops=['BT /F 8 Tf %d %d Td (%d) Tj ET'%(r.randrange(500),r.randrange(680),r.randrange(999)) for _ in range(220)]
    if k=='pdfmask':ops=['BI /W 120 /H 80 /BPC 1 /IM true /F /ASCIIHexDecode ID',r.randbytes(1200).hex()+'>','EI']
    raw='\n'.join(ops).encode()
    objects=[b'<< /Type /Catalog /Pages 2 0 R >>',b'<< /Type /Pages /Count 1 /Kids [3 0 R] >>',
      b'<< /Type /Page /Parent 2 0 R /Resources << /Font << /F 5 0 R >> >> /Contents 4 0 R /MediaBox [0 0 600 800] >>',
      b'<< /Length %d >>\nstream\n'%len(raw)+raw+b'\nendstream',b'<< /Type /Font /Subtype /Type1 /BaseFont /Courier >>']
    x=b'%PDF-1.4\n'; offsets=[]
    for i,o in enumerate(objects,1):
        offsets.append(len(x))
        x+=b'%d 0 obj\n'%i+o+b'\nendobj\n'
    return x+b'xref\n0 6\n0000000000 65535 f \n'+b''.join(b'%010d 00000 n \n'%p for p in offsets)+b'trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n'%len(x)
def make(item,*,unlock=False):
    if item['split']=='fresh' and not unlock:raise ValueError('requires lock')
    k=item['key']; r=random.Random(item['seed']); c=item['category']
    def lines(rows):return ('\n'.join(rows)+'\n').encode()
    if c==4:return db(k,r)
    if c==7:return pdf(k,r)
    if k=='epigraph':return lines(f'دفتر رقم {i} • باب {r.randrange(16)} في اختلاف الطرق والمنازل' for i in range(118))
    if k=='atomfeed':return b'<feed>'+lines(f'<entry xml:lang="fi"><id>{i}</id><title>{r.choice(["meri","koti","metsä"])}</title></entry>' for i in range(180))+b'</feed>'
    if k=='manpage':return lines(f'.SH TASK {i}\n.PP\nTo select ring {r.randrange(500)} press the lower key twice.' for i in range(74))
    if k=='syllabary':return lines(''.join(chr(0x3041+r.randrange(78)) for j in range(r.randint(8,31))) for i in range(83))
    if k=='ical':return lines(f'BEGIN:VEVENT\r\nSUMMARY:shift {r.randrange(300)}\r\nUID:s{i}\r\nEND:VEVENT\r' for i in range(99))
    if k=='ddlgraph':return lines(f'CREATE INDEX ix_{i} ON node_{r.randrange(19)} (id, label);' for i in range(199))
    if k=='auditview':return lines(f'SELECT branch, COUNT(*) FROM accounts WHERE alert = {i} GROUP BY branch;' for i in range(60))
    if k=='grantplan':return lines(f'GRANT SELECT ON part{i%29} TO team{r.randrange(80)};' for i in range(160))
    if k=='windowsql':return lines(f'SELECT sum(price) OVER (PARTITION BY aisle ORDER BY day ROWS {i} PRECEDING) FROM weekly;' for i in range(115))
    if k=='trigram':return lines(f"UPDATE titles SET s=lower(s) WHERE s LIKE '%{r.randbytes(2).hex()}%';" for i in range(179))
    if k=='ndjson':return lines(json.dumps({'s':r.randrange(170),'t':[i%9,i%7],'ok':i%13==0}) for i in range(250))
    if k=='syslog':return lines(f'<{i%4}>node{r.randrange(17)}: spool[{i}]: flush {r.randrange(990)} packets' for i in range(184))
    if k=='tabular':return lines(','.join(str((i*j)%89) for j in range(i%13+1)) for i in range(570))
    if k=='fixedquote':return lines(f'"lot,{i:06}";"a""b";"{r.random():.4f}"' for i in range(240))
    if k=='ndtrace':return lines(f'@{r.randrange(0x100000):08x} '+('  '*r.randrange(16))+f'return#{i%19}' for i in range(380))
    if k=='checker':return b'P4\n184 143\n'+bytes(0x3c if (x^y)&8 else 0xc3 for y in range(143) for x in range(23))
    if k=='sprite':return b'P6\n90 59\n255\n'+b''.join(bytes((22,93,157) if (x-48)**2+(y-22)**2<211 else (0,13,64)) for y in range(59) for x in range(90))
    if k=='spectrum':return b'P5\n113 55\n65535\n'+b''.join(struct.pack('>H',int(31000+30000*math.sin(x*.0017*y))) for y in range(55) for x in range(113))
    if k=='netpbm':return b'P2\n83 52\n255\n'+lines(' '.join(str((x*y)%251) for x in range(83)) for y in range(52))
    if k=='stripes':return b'P5\n125 97\n255\n'+b''.join(bytes([r.randrange(256)])*125 for y in range(97))
    if k=='macpaint':return bytes(512)+b''.join(bytes([185, r.randrange(2)*255]) for _ in range(720))
    if k=='fax':return bz2.compress(bytes((i//73 ^ (i%11))%256 for i in range(26000)))
    if k=='deflate':return zlib.compress(lines(f'leaf-{r.randrange(190000)}' for _ in range(1724)))
    if k=='xz':return lzma.compress(r.randbytes(6339))
    if k=='icon':
        # One 32x32 DIB, 32-bit BGRA, with explicit AND mask.
        dib=struct.pack('<IiiHHIIiiII',40,32,64,1,32,0,4096,0,0,0,0)+b''.join(bytes([i%32,24,i//32,255]) for i in range(1024))+bytes(128)
        return struct.pack('<HHHBBBBHHII',0,1,1,32,32,0,0,1,32,len(dib),22)+dib
    if k in ('square','pcmstereo','ulaw','pulse'):
        rate=16000; nch=1; width=2; fmt=1
        if k=='square':raw=words('h',(2500 if i%193<97 else -2300 for i in range(5401)))
        if k=='pcmstereo':
            nch=2
            raw=words('h',(int(2000*math.sin(i*i*.00017+j*.67)) for i in range(3520) for j in range(2)))
        if k=='ulaw':
            width=1; fmt=7
            raw=bytes(r.randrange(16)+224 if i%37 else 18 for i in range(4800))
        if k=='pulse':raw=words('h',(int((1-(i%622)/622)**4*19997) for i in range(3172)))
        extra=struct.pack('<H4sII',0,b'fact',4,len(raw)) if fmt==7 else b''
        body=b'WAVEfmt '+struct.pack('<IHHIIHH',16+(2 if extra else 0),fmt,nch,rate,nch*rate*width,nch*width,width*8)+extra+b'data'+struct.pack('<I',len(raw))+raw
        return b'RIFF'+struct.pack('<I',len(body))+body
    if k=='yuvbars':return b'YUV4MPEG2 W64 H32 F24:1 Ip A1:1 C420jpeg\n'+b''.join(b'FRAME\n'+bytes(35+65*((x//16+j)%4) for x in range(2048))+bytes([128])*1024 for j in range(4))
    if k=='cadence':return words('Q',((i*1000000)//24 for i in range(2200)))
    if k=='angle':return words('H',((45671+7613*i)%65536 for i in range(5701)))
    if k=='impulses':return words('I',(100+(i//61)*17+r.randint(0,5) for i in range(4053)))
    if k=='trajectory':
        # Lattice path with a direction change after a coast and one missing packet.
        return words('I',(v&0xffffffff for i in range(1980) if i!=873 for v in (626384+109*i-211*max(i-700,0),9932+547*i+42*max(i-1122,0))))
    if k=='encoder':
        # Variable pulse gaps of a coded wheel with an index mark, one sensor read error.
        times=[]; t=7789
        for i in range(3520):
            t+=(16,19,14,50,13,11,17,25,18,54,19)[i%11]*139
            times.append(t+(117 if i==1310 else 0))
        return words('I',times)
    if k=='halfvec':return words('e',(r.gauss(0,0.009) for _ in range(3328)))
    if k=='weights':
        v=bytes(r.choices(range(16),weights=range(1,17),k=8192))
        h=json.dumps({'q.scale':{'dtype':'U8','shape':[128,64],'data_offsets':[0,8192]}}).encode()
        h+=b' '*(-len(h)%8)
        return words('Q',[len(h)])+h+v
    if k=='f32':return words('f',(math.tanh((i-300)/90) for j in range(5) for i in range(610)))
    if k=='csr':
        rows=[sorted(r.sample(range(300),r.randrange(1,12))) for _ in range(312)]
        from itertools import accumulate
        return words('I',accumulate(map(len,rows),initial=0))+words('H',(i for row in rows for i in row))+words('f',(r.random() for row in rows for _ in row))
    if k=='lut':return bytes(round(255*abs(math.cos(i*.27))**3) for i in range(8903))
    if k=='golang':return lines(f'func f{i}(x uint32) uint32 {{ return (x >> {i%7}) ^ {r.randrange(1000)} }}' for i in range(132))
    if k=='asm':return lines(f'.L{i}:\n  add x0, x1, #{r.randrange(128)}\n  b .L{(i+7)%170}' for i in range(170))
    if k=='javascript':return lines(f'const k{i} = new Set({r.sample(range(130),12)});' for i in range(140))
    if k=='lua':return lines(f'if arg == {i} then return "{r.choice(["blue","green","rose"])}" end' for i in range(180))
    if k=='bytecode':return b''.join(b'\x48\x8d\x05'+words('i',[r.randrange(-26000,26000)])+b'\x90\x90' for _ in range(1040))
    if k=='rna':return lines(f'>hairpin-{i}\n'+''.join(r.choices('AUGC',k=89)) for i in range(130))
    if k=='archive':
        f=io.BytesIO()
        with tarfile.open(fileobj=f,mode='w',format=tarfile.USTAR_FORMAT) as z:
            for i in range(12):
                a=tarfile.TarInfo(f'jobs/{i:02d}.meta'); v=r.randbytes(11)+bytes(i*3)
                a.size=len(v); z.addfile(a,io.BytesIO(v))
        return f.getvalue()
    if k=='subtitles':return lines(f'{i}\n00:01:{i%60:02d},010 --> 00:01:{i%60:02d},950\nTrack {r.randint(1,77)} ready.\n' for i in range(1,101))
    if k=='bdf':return b'STARTFONT 2.1\nFONT mine\nSIZE 8 72 72\nFONTBOUNDINGBOX 8 8 0 0\nCHARS 96\n'+lines(f'STARTCHAR g{i}\nENCODING {i+32}\nSWIDTH 1000 0\nDWIDTH 8 0\nBBX 8 8 0 0\nBITMAP\n'+'\n'.join(f'{x:02X}' for x in r.randbytes(8))+'\nENDCHAR' for i in range(96))+b'ENDFONT\n'
    if k=='mixed':return b''.join(r.randbytes(i)+b'#'*i+b'width=one\n'*i for i in range(45))
    if k=='one':return b'\x90'
    if k=='randbytes':return r.randbytes(8463)
    if k=='steps':return b''.join(bytes([i])*((i*47)%141) for i in range(156))
    if k=='nearcycle':return b''.join(b'k'*(i%5)+b'abba'*11+bytes([i]) for i in range(180))
    if k=='skew':return bytes(r.choices(range(12),[10000,500,100,30,10,6,5,4,3,2,1,1],k=13671))
    raise KeyError(k)

if __name__=='__main__':
    print(json.dumps(list(catalog()),indent=1))
