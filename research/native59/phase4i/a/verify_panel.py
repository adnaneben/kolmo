"""Offline checks. Print stable JSONL with --emit or compare with committed dev.jsonl."""
import ast
import bz2
import csv
import hashlib
import io
import json
from pathlib import Path
import re
import sqlite3
import struct
import subprocess
import sys
import tarfile
import wave
import xml.etree.ElementTree as ET
import zlib

import panel


def check(ok, label):
    if not ok:
        raise ValueError(label)


def pdf(data):
    pos, = re.findall(rb'startxref\n(\d+)\n%%EOF\n$', data)
    table = data[int(pos):].splitlines()
    count = int(table[1].split()[1])
    check(table[0] == b'xref' and table[2].startswith(b'0000000000 65535'), 'xref')
    for i, row in enumerate(table[3:count+2], 1):
        check(data[int(row[:10]):].startswith(b'%d 0 obj\n'%i), 'object')
    size, attr, stream = re.findall(rb'/Length (\d+) (.*?)>>\nstream\n(.*?)\nendstream',
                                    data, re.S)[0]
    check(len(stream) == int(size), 'stream length')
    if b'FlateDecode' in attr:
        check(zlib.decompress(stream).count(b' c S\n') == 720, 'Flate')


def semantics(k, data):
    if k in ('xml','svg'):
        check(ET.fromstring(data).tag in ('r','{http://www.w3.org/2000/svg}svg'), k)
        return 'ElementTree'
    if k in ('ddl','inserts','catalogue','overflow','indexed'):
        db = sqlite3.connect(':memory:')
        try:
            if k in ('ddl','inserts'):
                db.executescript(data.decode())
            else:
                db.deserialize(data)
            check(db.execute('PRAGMA integrity_check').fetchall() == [('ok',)], k)
            query = dict(ddl='sqlite_schema', inserts='crafts', catalogue='books',
                         overflow='photo', indexed='trips')[k]
            count = db.execute('SELECT count(*) FROM ' + query).fetchone()[0]
            check(count == dict(ddl=65,inserts=127,catalogue=160,overflow=1,indexed=140)[k], k)
        finally:
            db.close()
        return 'SQLite'
    if k == 'csv':
        rows = list(csv.reader(io.StringIO(data.decode()), strict=True))
        check(len(rows)==286 and all(len(row)==3 for row in rows), k)
        return 'csv.reader'
    if k == 'jsonl':
        check([json.loads(row)['t'] for row in data.splitlines()] == list(range(171)), k)
        return 'json.loads'
    if k == 'bzip2':
        check(len(bz2.decompress(data)) == 16384, k)
        return 'bz2'
    if k.startswith('pdf'):
        pdf(data)
        return 'xref+stream'
    if k == 'wav':
        with wave.open(io.BytesIO(data)) as src:
            check(src.getparams()[:4] == (2,2,16000,2816), k)
            check(src.readframes(2816) == data[44:], k)
        return 'wave'
    if k == 'tar':
        with tarfile.open(fileobj=io.BytesIO(data),mode='r:') as archive:
            check(len(archive.getnames())==7, k)
            check(all(archive.extractfile(f).read().count(b'\n') == 11 for f in archive), k)
        return 'tarfile'
    if k == 'python':
        ast.parse(data)
        return 'AST'
    if k == 'npy':
        h = int.from_bytes(data[8:10],'little')
        metadata = ast.literal_eval(data[10:10+h].decode())
        check(metadata['shape']==(32,32) and len(data)-10-h==8192, k)
    elif k == 'safetensors':
        h = int.from_bytes(data[:8],'little')
        info = json.loads(data[8:8+h])['gain']
        check(info['data_offsets']==[0,len(data)-8-h] and info['dtype']=='F16', k)
    elif k == 'gguf':
        check(data[:4]==b'GGUF' and len(data)==96+48*40*4, k)
    elif k == 'parquet':
        n = int.from_bytes(data[-8:-4],'little')
        check(data[:4]==data[-4:]==b'PAR1' and 0<n<1024, k)
        values = struct.unpack('<1700i',data[-8-n-6800:-8-n])
        check(values[0:131] == values[131:262] and len(set(values))==131, k)
    elif k == 'psd':
        check(data[:4]==b'8BPS' and sum(struct.unpack('>96H',data[40:232]))==len(data)-232, k)
    elif k == 'gif':
        i, codes = 30, bytearray()
        while data[i]:
            codes.extend(data[i+1:i+1+data[i]])
            i += 1+data[i]
        check(data[i:]==b'\0;' and codes[-1]==5, k)
        check(all((int.from_bytes(codes[i:i+3],'little')>>j)&7==4
                  for i in range(0,len(codes)-1,3) for j in (0,6,12,18)), k)
    elif k == 'aiff':
        check(data[:4]==b'FORM' and int.from_bytes(data[4:8],'big')==len(data)-8, k)
    elif k == 'bmp':
        check(int.from_bytes(data[2:6],'little')==len(data)==54+160*62, k)
    elif k in ('pgm','ppm'):
        check(len(data.split(b'\n',3)[-1]) == (99*67 if k=='pgm' else 41*53*6), k)
    elif k == 'y4m':
        frames = data.split(b'FRAME\n')
        check(len(frames)==7 and all(len(x)==2304 for x in frames[1:]), k)
    elif k == 'fasta':
        check(len(data.splitlines())==101 and set(b''.join(data.splitlines()[1:]))==set(b'ACGT'), k)
    else:
        return 'raw only'
    return 'partial layout'


def records(poppler=False):
    dev = panel.catalog('dev')
    reserve = panel.catalog('transfer')  # metadata only
    check(len(set(r['id'] for r in dev+reserve)) == 65, 'families')
    for cat in range(1,14):
        check(sum(r['category']==cat for r in dev)==3 and
              sum(r['category']==cat for r in reserve)==2, 'category floor')
    hashes = set()
    for row in dev:
        k = row['kind']
        data = panel.generate(row['id'])
        if poppler and k.startswith('pdf'):
            result = subprocess.run(['pdfinfo','-'],input=data,capture_output=True,check=True)
            check(re.search(rb'Pages:\s+1\n',result.stdout) and not result.stderr, k)
        h = hashlib.sha256(data).hexdigest()
        check(h not in hashes and len(data)<16384, k)
        hashes.add(h)
        yield dict(row, raw_bytes=len(data), sha256=h, check=semantics(k,data))


if __name__ == '__main__':
    if sys.argv[1:] not in ([],['--emit'],['--poppler']):
        raise SystemExit('expected no arguments, --emit or --poppler')
    out = ''.join(json.dumps(rec,sort_keys=True)+'\n' for rec in records('--poppler' in sys.argv))
    if '--emit' in sys.argv:
        print(out,end='')
    else:
        check(out==Path(__file__).with_name('dev.jsonl').read_text(),'manifest drift')
        print('39 dev files verified, transfer metadata only')
