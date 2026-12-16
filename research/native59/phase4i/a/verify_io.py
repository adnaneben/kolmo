"""Check row completeness, pin provenance, input and restoration digests and byte costs."""
# SPDX-License-Identifier: Apache-2.0
import json
from pathlib import Path
import struct
import sys

from io_probe import H, HERE, PLAN, directory, large, pipe
from paths import PINS, GIB, MIB, check, digest


def wire(record):
    check(record['stored']>0 and len(bytes.fromhex(record['wire']))==32,'wire record')


def restored(record, src):
    wire(record)
    check(record['raw']==len(src) and record['sha']==digest(src),'source')
    check(record['readers']=={a:record['sha'] for a in PINS},'reader')


def regular(record, src):
    restored(record,src)
    check(sum(record['blocks'])==len(src) and len(record['blocks'])==len(
        record['route'].split(',')),'blocks')


def audit(rec, gen):
    check(rec['level']==PLAN['level']==1 and rec['memory']==GIB==PLAN['memory_bytes']
          and rec['requested_threads']==PLAN['threads']==1,'settings')
    group = rec['group']
    params = PLAN['groups'][group]
    if group=='large':
        regular(rec,gen)
        check(len(gen)==params['raw_bytes'] and len(rec['blocks'])>=params['require_blocks'],'S3')
        n = len(gen)
        queries = [('head',0,1),('cross',rec['blocks'][0]-11,29),
                   ('tail',n-7,31),('end',n,1),('beyond',n+1,1),('truncated',n-4,4)]
        for item, query in zip(rec['ranges'],queries,strict=True):
            tag, off, length = query
            check((item['label'],item['start'],item['length'])==query,'range request')
            check((item['wire']==rec['wire'])==(tag!='truncated'),'range frame')
            expected = b'' if tag=='truncated' else gen[off:off+length]
            if tag=='truncated':
                check(item['rc']==-1,'truncated')
            else:
                check(item['rc']==(-16 if tag=='beyond' else len(expected)),'range status')
            check(item['sha']==digest(expected),'range output')
    elif group=='pipe':
        restored(rec,gen)
        n = len(gen)
        check(n==params['raw_bytes'] and sum(rec['writes'])==n and min(rec['writes'])==1,'writes')
        check([f['n'] for f in rec['frames']]==[MIB,MIB,23],'segments')
        for frame in rec['frames']:
            wire(frame)
        check(rec['overhead']==44==rec['stored']-sum(f['stored'] for f in rec['frames']),'framing')
        short = rec['short']
        check(short==dict(limit=n-1,rc=-7,emitted=2*MIB,sha=digest(gen[:2*MIB])),'partial output')
    elif group=='directory':
        wire(rec)
        payload = bytearray()
        for row,(name,src) in zip(rec['batch'],gen,strict=True):
            check(name==row['name'],'path')
            payload.extend(struct.pack('<I32s',len(src),name.encode())+src)
            regular(row,src)
        check(rec['readers']=={arm:digest(payload) for arm in PINS}
              and rec['envelope']==digest(payload),'envelope')
        check(len(gen)==params['entries'] and sum(len(src) for _,src in gen)==rec['raw'],'batch')
        check(rec['batch_bytes']==sum(x['stored'] for x in rec['batch']),'separate')
        check(0<rec['unique_chunks']<rec['chunks'] and 0<rec['unique_bytes']<rec['raw'],'dedup')
        check(rec['table_bytes']+rec['store_frame']+40==rec['stored']<=rec['capacity'],'table')
    else:
        raise ValueError(group)


def verify(root=None):
    path = (root or HERE)/'io-build.json'
    meta = json.loads(path.read_text())
    check(meta['extra']==digest((HERE/'extra.c').read_bytes()) and
          meta['driver']==digest((H/'path/fd.c').read_bytes()) and
          meta['generator']==digest((HERE/'io_probe.py').read_bytes()) and
          meta['plan']==digest((HERE/'io-plan.json').read_bytes()),'source provenance')
    original = json.loads((H/'path/binaries.json').read_text())
    check(list(PINS)==PLAN['systems']==PLAN['readers'],'pins')
    for arm in PINS:
        b = meta['builds'][arm]
        check(b['library']==original['builds'][arm]['library'] and b['pin']==PINS[arm],'library')
        if root:
            check(b['exe']==digest((root/arm).read_bytes()) and
                  b['extra']==digest((root/(arm+'-extra')).read_bytes()),'executable')
    keys = [(g,a) for g in PLAN['groups'] for a in PINS]
    if root:
        text = ''.join((root/f'{g}-{a}.json').read_text() for g,a in keys)
    else:
        text = (HERE/'io.jsonl').read_text()
    rows = [json.loads(line) for line in text.splitlines()]
    check([(r['group'],r['arm']) for r in rows]==keys,'coverage')
    for group in PLAN['groups']:
        gen = {'directory':directory,'large':large,'pipe':pipe}[group]()
        signatures = set()
        for r in rows:
            if r['group']==group:
                audit(r,gen)
                signatures.add((r['wire'],r['stored'],tuple((v['wire'],v['stored'])
                                for v in r.get('batch',[]))))
        check(len(signatures)==1,'recorded cross-pin byte identity')
        del gen
    if root:
        (root/'io.jsonl').write_text(text)
    print('9 path cells checked, 3 pins and 18 range calls')


if __name__=='__main__':
    verify(Path(sys.argv[1]) if len(sys.argv)==2 else None)
