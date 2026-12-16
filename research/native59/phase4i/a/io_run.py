"""Untimed generated I/O checks, separate from the population used to rank candidates."""
# SPDX-License-Identifier: Apache-2.0
import json
import os
from pathlib import Path
import struct
import subprocess as sp
import sys
import tempfile
import threading

from io_probe import HERE, H, PLAN, directory, large, pipe
from paths import (PINS, ENV, FLAGS, CC, prepare, call, command, check, digest, GIB,
                   MIB, layout, inspect_stream)


def build(root, exports):
    check(not root.exists(), 'use a new scratch path')
    prepare(root, exports, True)
    meta = json.loads((root/'binaries.json').read_text())
    del meta['panel_blob']   # 4H generator is never used
    meta['generator'] = digest((HERE/'io_probe.py').read_bytes())
    meta['plan'] = digest((HERE/'io-plan.json').read_bytes())
    meta['extra'] = digest((HERE/'extra.c').read_bytes())
    for arm in PINS:
        pin = exports/arm
        args = [CC,*FLAGS,'-Wall','-Wextra','-Werror','-I'+str(pin/'src'),
                str(HERE/'extra.c'),str(pin/'build/libkolmo.a'),'-lpthread','-lm',
                '-o',str(root/(arm+'-extra'))]
        command(*args)
        meta['builds'][arm]['extra'] = digest((root/(arm+'-extra')).read_bytes())
        meta['builds'][arm]['extra_argv'] = [x.replace(str(root),'$OUT').replace(
            str(exports),'$LIBS').replace(str(HERE),'$A') for x in args]
    (root/'io-build.json').write_text(json.dumps(meta,sort_keys=True,indent=2)+'\n')


def extra(root, arm, mode, data, *args):
    cmd = [str(root/(arm+'-extra')),mode,str(len(data)),*map(str,args)]
    result = sp.run(cmd,env=ENV,input=data,capture_output=True,check=True)
    return list(map(int,result.stderr.split())), result.stdout


def regular(root, arm, data):
    rc, wire = call(root,arm,'file',1,True,data)
    check(rc==len(wire)>0,'regular encode')
    view = layout(wire,len(data))
    sha = digest(data)
    rec = dict(raw=len(data),sha=sha,wire=digest(wire),stored=rc,route=view['route'],
               nominal=view['nominal'],blocks=[b['raw'] for b in view['blocks']],readers={})
    for reader in PINS:
        code, raw = call(root,reader,'file',1,False,wire)
        rec['readers'][reader] = digest(raw)
        check(code==len(data) and raw==data and rec['readers'][reader]==sha,'regular decode')
        del raw
    return rec,wire


def s3(root, arm):
    data = large()
    rec, wire = regular(root,arm,data)
    n = len(data)
    check(n==PLAN['groups']['large']['raw_bytes'] and len(rec['blocks'])>=2,'S3')
    rec['ranges'] = []
    for label,src,off,length in [('head',wire,0,1),('cross',wire,rec['blocks'][0]-11,29),
        ('tail',wire,n-7,31),('end',wire,n,1),('beyond',wire,n+1,1),
        ('truncated',wire[:-1],n-4,4)]:
        (rc,), raw = extra(root,arm,'range',src,off,length)
        expected = data[off:off+length]
        if label in ('beyond','truncated'):
            check(rc<0 and not raw,'range refusal')
        else:
            check(rc==len(expected) and raw==expected,'range bytes')
        rec['ranges'].append(dict(label=label,start=off,length=length,rc=rc,
                                  wire=digest(src),sha=digest(raw)))
    return rec


def fragmented(root, arm, data):
    # Parent writes to one FIFO and drains the other. Reads can coalesce.
    args = [str(root/arm),'encode','pipe','1',str(GIB),'0']
    with sp.Popen(args,stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.PIPE,env=ENV) as proc:
        chunks = []
        def drain():
            while block := proc.stdout.read(4096):
                chunks.append(block)
        thread = threading.Thread(target=drain)
        thread.start()
        pos = 0
        writes = []
        for end in [1,3,7,16,4095,4096,4097,MIB-1,MIB,MIB+1,2*MIB-1,2*MIB,len(data)]:
            while pos < end:
                count = os.write(proc.stdin.fileno(),data[pos:min(end,pos+16384)])
                check(count>0,'pipe write')
                writes.append(count)
                pos += count
        proc.stdin.close()
        thread.join()
        wire = b''.join(chunks)
        check(proc.wait()==0 and int(proc.stderr.read())==len(wire)>0,'pipe encode')
    return wire,writes


def segmented(root,arm):
    data = pipe()
    n = len(data)
    check(n==PLAN['groups']['pipe']['raw_bytes'],'pipe size')
    wire, writes = fragmented(root,arm,data)
    frames = inspect_stream(wire,n)
    rec = dict(raw=n,sha=digest(data),stored=len(wire),wire=digest(wire),writes=writes,
               frames=frames,overhead=len(wire)-sum(x['stored'] for x in frames),readers={})
    for reader in PINS:
        rc, raw = call(root,reader,'pipe',1,False,wire,limit=n)
        rec['readers'][reader] = digest(raw)
        check(rc==n and raw==data and rec['readers'][reader]==rec['sha'],'pipe decode')
    rc, raw = call(root,arm,'pipe',1,False,wire,limit=n-1)
    check(rc<0 and raw==data[:len(raw)] and len(raw)<=n-1,'pipe refusal')
    rec['short'] = dict(limit=n-1,rc=rc,emitted=len(raw),sha=digest(raw))
    return rec


def folders(root,arm):
    entries = directory()
    payload = bytearray()
    batch = []
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        for name, data in entries:
            path = Path(tmp)/name
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(data)
        for name, original in entries:
            data = (Path(tmp)/name).read_bytes()
            check(data==original,'fixture')
            payload.extend(struct.pack('<I32s',len(data),name.encode())+data)
            rec,_ = regular(root,arm,data)
            batch.append(dict(rec,name=name))
    stats,wire = extra(root,arm,'pack',payload)
    fields = ['stored','capacity','raw','chunks','unique_chunks','unique_bytes','store_frame','table_bytes']
    rec = dict(zip(fields,stats,strict=True),wire=digest(wire),envelope=digest(payload),readers={},
               batch=batch,batch_bytes=sum(x['stored'] for x in batch))
    check(len(wire)==rec['stored'] and rec['raw']==sum(x['raw'] for x in batch),'archive size')
    for reader in PINS:
        status, raw = extra(root,reader,'unpack',wire)
        rec['readers'][reader] = digest(raw)
        check(not status and raw==payload and rec['readers'][reader]==rec['envelope'],'directory bytes')
    return rec


if __name__=='__main__':
    name = sys.argv[1]
    root = Path(sys.argv[2]).resolve()
    if name=='build':
        build(root,Path(sys.argv[3]).resolve())
    else:
        arm = sys.argv[3]
        check(arm in PINS,'system')
        output = root/f'{name}-{arm}.json'
        check(not output.exists(),'already collected')
        meta = json.loads((root/'io-build.json').read_text())
        for pin in PINS:
            b = meta['builds'][pin]
            check(b['pin']==PINS[pin] and b['exe']==digest((root/pin).read_bytes())
                  and b['extra']==digest((root/(pin+'-extra')).read_bytes()),'build identity')
        row = {'large':s3,'pipe':segmented,'directory':folders}[name](root,arm)
        obj = dict(row,arm=arm,group=name,level=1,requested_threads=1,memory=GIB)
        output.write_text(json.dumps(obj,sort_keys=True,separators=(',',':'))+'\n')
        print(name,arm,row['raw'],row['stored'])
