"""Phase 4I generated comparison panel. Import and catalog never build fixtures.

The lead must lock the candidate, settings, split and compiler before transfer.
No paths, filenames, labels or seeds are passed to any compressor.
"""
import bz2
import hashlib
import io
import json
import sqlite3
from struct import pack
import tarfile
import zipfile
import zlib


# Each row is one §6 category. Columns 0..2 are development and 3..4 transfer.
KINDS = (
    ('arabic', 'xml', 'svg', 'html', 'dialogue'),
    ('ddl', 'inserts', 'copy', 'queries', 'migration'),
    ('jsonl', 'csv', 'log', 'tsv', 'json'),
    ('catalogue', 'overflow', 'indexed', 'freelist', 'withoutrowid'),
    ('pgm', 'bmp', 'ppm', 'pam', 'tiff'),
    ('gif', 'bzip2', 'psd', 'jpeg', 'png'),
    ('pdftext', 'pdfvector', 'pdfflate', 'pdfraster', 'pdfattachment'),
    ('wav', 'aiff', 'y4m', 'au', 'midi'),
    ('integer', 'ieee', 'npy', 'decimal', 'matrix'),
    ('safetensors', 'gguf', 'parquet', 'onnx', 'tflite'),
    ('csrc', 'python', 'js', 'rust', 'wasm'),
    ('fasta', 'tar', 'mixed', 'fastq', 'zip'),
    ('empty', 'rotation', 'noise', 'echo', 'drift'),
)


def catalog(split):
    if split not in ('dev', 'transfer'):
        raise ValueError('split')
    rows = []
    for category, group in enumerate(KINDS, 1):
        for i, kind in enumerate(group):
            if (i < 3) != (split == 'dev'):
                continue
            name = f'a{category:02}_{kind}'
            key = hashlib.sha256(('kolmo/4I/a/' + name).encode()).digest()
            rows.append(dict(id=name, category=category, kind=kind, split=split,
                             seed=int.from_bytes(key[:4], 'big'),
                             source='panel.py', rights='original generated control'))
    return rows


def generate(id, *, locked=False):
    for split in ('dev', 'transfer'):
        for row in catalog(split):
            if id == row['id']:
                if split == 'transfer' and locked is not True:
                    raise ValueError('transfer requires the lead lock')
                k, s = row['kind'], row['seed']
                if row['category'] == 4:
                    return _database(k, s)
                if row['category'] == 7:
                    return _pdf(k, s)
                data = (_dev if split == 'dev' else _transfer)(k, s)
                return data.encode('utf-8') if isinstance(data, str) else data
    raise ValueError('unknown panel id')


def _prng(seed, n):
    return hashlib.shake_256(pack('<I', seed)).digest(n)


def _database(k, s):
    db = sqlite3.connect(":memory:")
    try:
        page = {'catalogue': 512, 'overflow': 1024, 'indexed': 4096,
                'freelist': 2048, 'withoutrowid': 1024}[k]
        db.executescript(f'PRAGMA page_size={page}; PRAGMA auto_vacuum=NONE;'
                         'PRAGMA secure_delete=ON; PRAGMA temp_store=MEMORY;')
        if k == 'catalogue':
            db.execute('CREATE TABLE books(id INTEGER PRIMARY KEY, shelf TEXT)')
            db.executemany('INSERT INTO books VALUES (?,?)',
                           [(i, f'aisle {(11*i+s)%37}') for i in range(160)])
        elif k == 'overflow':
            db.execute('CREATE TABLE photo(raw BLOB)')
            db.execute('INSERT INTO photo VALUES (?)', (_prng(s, 7153),))
        elif k == 'indexed':
            db.executescript('CREATE TABLE trips(origin, destination, km INTEGER);'
                             'CREATE INDEX distance ON trips(km,origin);')
            db.executemany('INSERT INTO trips VALUES (?,?,?)',
                           [(i%13, i%29, (s+i*i)%571) for i in range(140)])
        elif k == 'freelist':
            db.execute('CREATE TABLE archive(memo TEXT)')
            db.executemany('INSERT INTO archive VALUES (?)',
                           [(f'meeting {s+i} ' * 18,) for i in range(32)])
            db.execute('DELETE FROM archive WHERE rowid > 6')
            if db.execute('PRAGMA freelist_count').fetchone()[0] == 0:
                raise ValueError('no free pages')
        elif k == 'withoutrowid':
            db.execute('CREATE TABLE chem(a,b,v,PRIMARY KEY(a,b)) WITHOUT ROWID')
            db.executemany('INSERT INTO chem VALUES (?,?,?)',
                           [(i//8, i%8, ((s+i)%97)/32) for i in range(300)])
        db.commit()
        if db.execute('PRAGMA integrity_check').fetchall() != [('ok',)]:
            raise ValueError('SQLite integrity')
        return db.serialize()
    finally:
        db.close()



def _pdf(k, s):
    def stream(body, attrs=b''):
        return b'<< /Length %d '%len(body) + attrs + b' >>\nstream\n' + body + b'\nendstream'

    # Objects 1..4 are catalogue, tree, page, contents. Optional object 5 is local.
    extra = []
    resources = names = b''
    if k == 'pdftext':
        resources = b'/Font << /A 5 0 R >>'
        extra = [b'<< /Type /Font /Subtype /Type1 /BaseFont /Courier >>']
        body = b'BT /A 10 Tf 25 735 Td 12 TL\n' + b''.join(
            b'(Parcel %d has shelf %d.) Tj T*\n'%(i, (s+i*7)%31) for i in range(55)) + b'ET'
        content = stream(body)
    elif k == 'pdfvector':
        content = stream(b'0.4 w\n' + b''.join(
            b'%d %d %d %d re S\n'%(x*30, y*36, (x*y+s)%25+1, 31-y)
            for x in range(18) for y in range(20)))
    elif k == 'pdfflate':
        body = b'1 0 0 RG\n' + b''.join(
            b'0 %d m 300 %d 480 %d 600 %d c S\n'%(y, (s+5*y)%720, y//2, 720-y)
            for y in range(720))
        content = stream(zlib.compress(body, 6), b'/Filter /FlateDecode')
    elif k == 'pdfraster':
        resources = b'/XObject << /Im 5 0 R >>'
        data = bytes(((x+s)^y)&255 for y in range(84) for x in range(101))
        extra = [stream(data, b'/Type /XObject /Subtype /Image /Width 101 /Height 84 '
                              b'/BitsPerComponent 8 /ColorSpace /DeviceGray')]
        content = stream(b'q 505 0 0 420 40 100 cm /Im Do Q')
    elif k == 'pdfattachment':
        names = b'/Names << /EmbeddedFiles << /Names [(note.txt) 6 0 R] >> >>'
        extra = [stream(b''.join(b'%08x\n'%((i**3+s)&0xffffffff) for i in range(613)),
                        b'/Type /EmbeddedFile'),
                 b'<< /Type /Filespec /F (note.txt) /EF << /F 5 0 R >> >>']
        content = stream(b'')
    objects = [b'<< /Type /Catalog /Pages 2 0 R '+names+b' >>',
               b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
               b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] '
               b'/Contents 4 0 R /Resources << '+resources+b' >> >>', content] + extra
    out = bytearray(b'%PDF-1.5\n%\xf9\xf8\xf7\xf6\n')
    xref = b'0000000000 65535 f \n'
    for i, obj in enumerate(objects, 1):
        xref += b'%010d 00000 n \n'%len(out)
        out += b'%d 0 obj\n'%i + obj + b'\nendobj\n'
    pos, count = len(out), len(objects)+1
    out += b'xref\n0 %d\n'%count + xref
    out += b'trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n'%(count, pos)
    return bytes(out)


def _dev(k, s):
    if k == 'arabic':
        return ''.join(f'في الصباح مر القطار بمحطة الوادي، وكان على الرصيف {(i+s)%61} مسافرًا.\n'
                       for i in range(52))
    if k == 'xml':
        return '<r xmlns:w="urn:wind">' + ''.join(
            f'<w:zone key="{i}"><dir>{(i*i+s)%360}</dir><v>{i%11}</v></w:zone>'
            for i in range(131)) + '</r>'
    if k == 'svg':
        return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256">' + ''.join(
            f'<circle cx="{x}" cy="{(s+17*x)%256}" r="2"/>' for x in range(256)) + '</svg>'
    if k == 'ddl':
        return ''.join(f'CREATE TABLE block_{i}(n INTEGER PRIMARY KEY, '
                       f'code VARCHAR({4+(s+i)%27}) NOT NULL, mark REAL);\n' for i in range(65))
    if k == 'inserts':
        return 'CREATE TABLE crafts(k INTEGER, t TEXT, v BLOB);\n' + ''.join(
            f"INSERT INTO crafts VALUES ({i},'l''été بحر',"
            + ('NULL' if i%5 else f"X'{(i+s)%65536:04x}'") + ');\n' for i in range(127))
    if k == 'copy':
        return 'COPY daily(day, qty) FROM stdin;\n' + ''.join(
            f'{i}\t{(3*i+s)%113}\n' for i in range(751)) + '\\.\n'
    if k == 'jsonl':
        return ''.join(json.dumps(dict(t=i,fruit=['pear','lime','fig'][(s+i)%3],
                                       ripe=i%17 == 0))+'\n' for i in range(171))
    if k == 'csv':
        return 'id,description,price\r\n' + ''.join(
            f'{i},"box, ""{i%9}""",{(s+i*153)%423}.20\r\n' for i in range(285))
    if k == 'log':
        return ''.join(f'2026-02-11T04:{i//60:02}:{i%60:02}Z '
                       f'INFO pump-{(s^i)%13} cycle {i//5}\n' for i in range(241))
    if k == 'pgm':
        return b'P5\n99 67\n255\n' + bytes((x*3+y*2+s)%256 for y in range(67) for x in range(99))
    if k == 'bmp':
        w, h = 53, 62
        body = b''.join(b''.join(bytes([x*4, y*4, (x*y+s)%256]) for x in range(w)) + b'\0'
                        for y in range(h))
        return (pack('<2sI4xIIiiHHIIiiII', b'BM', len(body)+54, 54, 40, w, h,
                     1, 24, 0, len(body), 0, 0, 0, 0) + body)
    if k == 'ppm':
        return b'P6\n41 53\n65535\n' + b''.join(
            pack('>HHH', (s+x*x)%65536, y*1000, (x^y)*257) for y in range(53) for x in range(41))
    if k == 'gif':
        # Min code size 2. Each pixel follows a clear, so all codes are 3 bits.
        codes = [v for i in range(96*88) for v in (4, (i//96+i//7+s)%2)] + [5]
        bits = sum(v << (3*j) for j, v in enumerate(codes))
        raw = bits.to_bytes((len(codes)*3+7)//8, 'little')
        sub = b''.join(bytes([len(raw[i:i+255])])+raw[i:i+255] for i in range(0,len(raw),255))
        return (b'GIF89a'+pack('<HHBBB',96,88,128,0,0)+b'\0\0\0\xff\xff\xff'
                + b','+pack('<HHHHBB',0,0,96,88,0,2)+sub+b'\0;')
    if k == 'bzip2':
        return bz2.compress(b''.join(pack('<HH', i%17, (i*23+s)%4019)
                                     for i in range(4096)), compresslevel=3)
    if k == 'psd':
        # Single-channel PackBits, one 64-byte literal and one run per line.
        header = pack('>4sH6xHIIHH12xH', b'8BPS',1,1,96,128,8,1,1)
        return header + pack('>H',67)*96 + b''.join(
            bytes([63]) + _prng((s+y)%2**32,64) + bytes([193,y]) for y in range(96))
    if k == 'wav':
        pcm = b''.join(pack('<hh', i%256*160-20480, (s+i*5)%128*100-6400) for i in range(2816))
        return (b'RIFF'+pack('<I',len(pcm)+36)+b'WAVEfmt '
                +pack('<IHHIIHH',16,1,2,16000,64000,4,16)+b'data'+pack('<I',len(pcm))+pcm)
    if k == 'aiff':
        pcm = _prng(s, 8192)
        return (b'FORM'+pack('>I',len(pcm)+46)+b'AIFFCOMM'+pack('>IHIHHQ',18,1,len(pcm)//2,
                16,0x400b,8000<<51)+b'SSND'+pack('>I8x',len(pcm)+8)+pcm)
    if k == 'y4m':
        return b'YUV4MPEG2 W48 H32 F24:1 Ip A1:1 C420jpeg\n' + b''.join(
            b'FRAME\n' + bytes(16+(x+y+3*t+s)%220 for y in range(32) for x in range(48))
            + b'\x80'*768 for t in range(6))
    if k == 'integer':
        return b''.join(pack('<iI', (i%43-20)*i, (s+i//4)%2**32) for i in range(1024))
    if k == 'ieee':
        return b''.join(pack('<IQ', [0x80000000,0x7f800000,0xff800000,0x7fc00000+(s+i)%3000][i%4],
                             0x7ff8000000000000+i) for i in range(610))
    if k == 'npy':
        desc = b"{'descr': '<f8', 'fortran_order': False, 'shape': (32, 32), }"
        return (b'\x93NUMPY\x01\x00'+pack('<H',118)+desc.ljust(117)+b'\n'
                + b''.join(pack('<d', ((x-y)**2+s%97)/32) for y in range(32) for x in range(32)))
    if k == 'safetensors':
        head = json.dumps({'gain':dict(dtype='F16',shape=[64,64],data_offsets=[0,8192])}).encode()
        head += b' ' * (-len(head)%8)
        return pack('<Q',len(head))+head+b''.join(pack('<e', ((i+s)%301-150)/128) for i in range(4096))
    if k == 'gguf':
        # v3 little endian, no key-value metadata, one F32 tensor, alignment 32.
        header = pack('<4sIQQQ6sIQQIQ',b'GGUF',3,1,0,6,b'kernel',2,48,40,0,0)
        return header + bytes(-len(header)%32) + b''.join(
            pack('<f', ((i*i+s)%997)/1024) for i in range(1920))
    if k == 'parquet':
        return _parquet(s)
    if k == 'csrc':
        return ''.join(f'unsigned scale_{i}(unsigned v) {{ return (v * {i+1}u + '
                       f'{(i+s)%67}u) >> {i%8}; }}\n' for i in range(118))
    if k == 'python':
        return 'def headings():\n' + ''.join(
            f'    yield {i}, "{(i+s)%360} degrees"\n' for i in range(182))
    if k == 'js':
        return 'const palette = {\n' + ''.join(
            f'  hue{i}: "#{(s+i*7919)%2**24:06x}",\n' for i in range(399)) + '};\n'
    if k == 'fasta':
        return '>generated_single_strand\n' + ''.join(
            ''.join('ACGT'[(j*j+j//29+s)%4] for j in range(i,i+72))+'\n' for i in range(0,7200,72))
    if k == 'tar':
        data = io.BytesIO()
        with tarfile.open(mode='w', fileobj=data, format=tarfile.USTAR_FORMAT) as archive:
            for i in range(7):
                content = (f'building {i} room {s+i}\n'*11).encode()
                item = tarfile.TarInfo(f'rooms/{i}.txt')
                item.size = len(content)
                archive.addfile(item, io.BytesIO(content))
        return data.getvalue()
    if k == 'mixed':
        return b'%PDF-0.0\n'+b'data follows\n'*150 + _prng(s,3000) + b'\x00\xff'*1200
    if k == 'empty':
        return b''
    if k == 'rotation':
        alphabet = _prng(s, 61)
        return b''.join(alphabet[i:]+alphabet[:i] for i in list(range(61))*2)
    if k == 'noise':
        return _prng(s, 12289)
    raise ValueError(k)


def _varint(v):
    out = bytearray()
    while v >= 128:
        out.append(128 | (v & 127))
        v >>= 7
    out.append(v)
    return bytes(out)


def _parquet(s):
    # Single required INT32 column, one V1 PLAIN data page. Thrift compact
    # protocol: positive field deltas and zigzag-encoded non-negative numbers.
    def num(v):
        return _varint(v*2)

    n = 1700
    data = b''.join(pack('<i', ((i+s)%131)**2) for i in range(n))
    size = num(len(data))
    page = (b'\x15\0\x15'+size+b'\x15'+size+b'\x2c\x15'+num(n)
            +b'\x15\0\x15\x06\x15\x06\0\0' + data)
    total = num(len(page))
    root = b'\x48\x04root\x15\x02\0'
    leaf = b'\x15\x02\x25\0\x18\x01v\0'
    meta = (b'\x15\x02\x19\x25\0\x06\x19\x18\x01v\x15\0\x16'+num(n)
            +b'\x16'+total+b'\x16'+total+b'\x26\x08\0')
    chunk = b'\x26\x08\x1c'+meta+b'\0'
    group = b'\x19\x1c'+chunk+b'\x16'+total+b'\x16'+num(n)+b'\0'
    footer = b'\x15\x02\x19\x2c'+root+leaf+b'\x16'+num(n)+b'\x19\x1c'+group+b'\0'
    return b'PAR1'+page+footer+pack('<I',len(footer))+b'PAR1'


def _transfer(k, s):
    if k == 'html':
        return '<!doctype html><title>Night bus</title>\n<ol>\n' + ''.join(
            f'  <li>Stop {i}, route {(s+3*i)%89}</li>\n' for i in range(161)) + '</ol>\n'
    if k == 'dialogue':
        return ''.join(f'— Où est la clé {i} ?\n— In locker {(s+29*i)%127}.\n'
                       for i in range(128))
    if k == 'queries':
        return ''.join(f'SELECT o.owner, COUNT(*) FROM orders o JOIN status u ON o.id=u.id '
                       f'WHERE u.flag={(s**2+i)%37} GROUP BY o.owner;\n' for i in range(72))
    if k == 'migration':
        return 'BEGIN;\n' + ''.join(
            f'ALTER TABLE codes RENAME COLUMN old{i} TO new{s%997}_{i};\n'
            for i in range(75)) + 'COMMIT;\n'
    if k == 'tsv':
        return ''.join('\t'.join(str((i*j+s)%991) for j in range(1,1+i%31))+'\n'
                       for i in range(1,139))
    if k == 'json':
        return json.dumps({f'sector{x}':[[f'{(x*y+s)%118}N',y/2] for y in range(x)]
                           for x in range(30)}, separators=(',',':'))
    if k == 'pam':
        return (b'P7\nWIDTH 61\nHEIGHT 49\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n'
                + b''.join(bytes((60,12,210,(x*x+y*y+s)%256)) for x in range(61) for y in range(49)))
    if k == 'tiff':
        w, h = 88, 87
        # Big-endian grayscale, one uncompressed strip.
        tags = ((256,w),(257,h),(258,8),(259,1),(262,1),(273,110),(278,h),(279,w*h))
        return (b'MM\0*\0\0\0\x08\0\x08'
                + b''.join(pack('>HHIHxx',tag,3,1,value) for tag,value in tags) + bytes(4)
                + bytes((s+(i*i>>5))%251 for i in range(w*h)))
    if k == 'jpeg':
        # Baseline, one component, all-zero coefficients. DC=0 and AC EOB
        # each use a one-bit code 0. Four 8x8 blocks end on a byte boundary.
        def segment(marker, data):
            return pack('>HH',marker,len(data)+2)+data
        table = b'\x01'+bytes(16)
        return (b'\xff\xd8'+segment(0xffdb, b'\0'+bytes([s%21+1])*64)
                +segment(0xffc0,pack('>BHHBBBB',8,256,512,1,1,17,0))
                +segment(0xffc4,b'\0'+table+b'\x10'+table)
                +segment(0xffda,b'\x01\x01\0\0\x3f\0')+bytes(512)+b'\xff\xd9')
    if k == 'png':
        def chunk(name, data):
            return pack('>I',len(data))+name+data+pack('>I',zlib.crc32(name+data))
        body = b''.join(b'\0'+bytes((x**3+y*s)%239 for x in range(129)) for y in range(78))
        return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',pack('>IIBBBBB',129,78,8,0,0,0,0))
                +chunk(b'IDAT',zlib.compress(body,9))+chunk(b'IEND',b''))
    if k == 'au':
        return pack('>4s5I',b'.snd',24,5920,2,11025,1)+bytes(
            ((i//32+s)%16 if i%90<8 else 0) for i in range(5920))
    if k == 'midi':
        melody = b''.join(bytes((0,144,48+(s+i)%24,80,48,128,48+(s+i)%24,0))
                          for i in range(600))+b'\0\xff\x2f\0'
        return b'MThd'+pack('>IHHH',6,0,1,96)+b'MTrk'+pack('>I',len(melody))+melody
    if k == 'decimal':
        return ''.join(f'{(i*i+s)%23}.{(i*19)%10000:04d}\n' for i in range(812))
    if k == 'matrix':
        return b''.join(pack('>h',((row^col)+s)%29 if row+col<72 else -1)
                        for row in range(72) for col in range(72))
    if k == 'onnx':
        # ModelProto with one float initializer also serving as the only output.
        def msg(field, body):
            return _varint(8*field+2)+_varint(len(body))+body
        n = 1317
        values = b''.join(pack('<f',((i+s)%37)/64) for i in range(n))
        init = b'\x08'+_varint(n)+b'\x10\x01'+msg(8,b'b')+msg(9,values)
        shape = msg(1,b'\x08'+_varint(n))
        output = msg(1,b'b')+msg(2,msg(1,b'\x08\x01'+msg(2,shape)))
        graph = msg(2,b'bias')+msg(5,init)+msg(12,output)
        return b'\x08\x08'+msg(7,graph)+msg(8,b'\x10\x0d')
    if k == 'tflite':
        return _tflite(s)
    if k == 'rust':
        return 'enum Status {\n' + ''.join(f'    State{i} = {i+(s%600)},\n' for i in range(261))+'}\n'
    if k == 'wasm':
        # Inert module with a custom section only.
        body = b'\x04meta'+b''.join(_varint(i*31+s%37) for i in range(2012))
        return b'\0asm\x01\0\0\0\0'+_varint(len(body))+body
    if k == 'fastq':
        raw = _prng(s,1536)
        return ''.join(f'@simulated_{i}\n'+''.join('TGCA'[v>>6] for v in raw[i:i+64])
                       +'\n+\n'+''.join(chr(33+v%39) for v in raw[i:i+64])+'\n'
                       for i in range(0,1536,64))
    if k == 'zip':
        buf = io.BytesIO()
        with zipfile.ZipFile(buf,'w') as archive:
            archive.writestr(zipfile.ZipInfo('angles.bin'), b''.join(
                pack('<H',(s+i*41)%360) for i in range(5040)),compress_type=zipfile.ZIP_DEFLATED)
        return buf.getvalue()
    if k == 'echo':
        pattern = _prng(s,2381)
        return pattern+_prng(s^0x80000000,7131)+pattern[3:]+b'trail'
    if k == 'drift':
        raw = _prng(s,8033)
        return bytes(v if i%109 < i//74 else i%5 for i,v in enumerate(raw))
    raise ValueError(k)


def _tflite(s):
    # FlatBuffer with one constant FLOAT32 output. All slots are four bytes.
    buf = bytearray(b'\0\0\0\0TFL3')

    def point(slot, offset):
        buf[slot:slot+4] = pack('<I',offset-slot)

    def table(*slots):
        vt = len(buf)
        size = 4+2*len(slots)
        buf.extend(pack('<HH',size,4+4*len(slots)))
        for i,value in enumerate(slots):
            buf.extend(pack('<H',0 if value is None else 4+i*4))
        buf.extend(bytes(-len(buf)%4))
        start = len(buf)
        buf.extend(pack('<I',start-vt))
        for value in slots:
            buf.extend(pack('<I',value or 0))
        return start

    def vector(slot, *values):
        point(slot,len(buf))
        buf.extend(pack('<I',len(values)))
        start = len(buf)
        for value in values:
            buf.extend(pack('<I',value))
        return start

    model = table(3,0,0,None,0)
    point(0,model)
    vector(model+8)
    graphs = vector(model+12,0)
    buffers = vector(model+20,0,0)
    sub = table(0,0,0,0)
    point(graphs,sub)
    tensors = vector(sub+4,0)
    vector(sub+8)
    vector(sub+12,0)
    vector(sub+16)
    tensor = table(0,None,1)
    point(tensors,tensor)
    vector(tensor+4,32,67)
    point(buffers,table())
    value = table(0)
    point(buffers+4,value)
    data = b''.join(pack('<f',0 if i%3 else ((i*s)%43-17)/16) for i in range(32*67))
    point(value+4,len(buf))
    buf.extend(pack('<I',len(data))+data)
    return bytes(buf)
